// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_CONTACTS_STABILITY_STABILIZER_HPP
#define IPTSD_CONTACTS_STABILITY_STABILIZER_HPP

#include "../contact.hpp"
#include "config.hpp"

#include <common/casts.hpp>
#include <common/types.hpp>

#include <gsl/gsl>

#include <algorithm>
#include <iterator>
#include <map>
#include <type_traits>
#include <vector>

namespace iptsd::contacts::stability {

template <class T>
class Stabilizer {
public:
	static_assert(std::is_floating_point_v<T>);

private:
	Config<T> m_config;

	// The last frame.
	std::vector<Contact<T>> m_last {};

	struct LiftState {
		// The highest amplitude the contact has reached.
		T peak;

		// The last non-zero movement of the contact.
		Vector2<T> move;
	};

	// The lift detection state of every contact in the last frame.
	std::map<usize, LiftState> m_lift {};

	// Temporary storage for building m_lift.
	std::map<usize, LiftState> m_lift_next {};

public:
	explicit Stabilizer(Config<T> config) : m_config {std::move(config)} {};

	/*!
	 * Resets the stabilizer by clearing the stored previous frames.
	 */
	void reset()
	{
		m_last.clear();
		m_lift.clear();
	}

	/*!
	 * Stabilizes all contacts of a frame.
	 *
	 * @param[in,out] frame The list of contacts to stabilize.
	 */
	void stabilize(std::vector<Contact<T>> &frame)
	{
		m_lift_next.clear();

		// Stabilize contacts
		for (Contact<T> &contact : frame)
			this->stabilize_contact(contact);

		std::swap(m_lift, m_lift_next);

		m_last.clear();

		// Save a copy of the new data
		std::copy(frame.begin(), frame.end(), std::back_inserter(m_last));
	}

private:
	/*!
	 * Stabilize a single contact.
	 *
	 * @param[in,out] contact The contact to stabilize.
	 */
	void stabilize_contact(Contact<T> &contact)
	{
		// Contacts that can't be tracked can't be stabilized.
		if (!contact.index.has_value())
			return;

		contact.stable = true;

		const usize index = contact.index.value();
		const auto wrapper = Contact<T>::find_in_frame(index, m_last);

		if (!wrapper.has_value()) {
			this->track_lift(index, contact, contact);
			return;
		}

		const Contact<T> &last = wrapper.value();

		if (m_config.lift_threshold.has_value())
			this->stabilize_lift(index, contact, last);

		if (m_config.size_threshold.has_value())
			this->stabilize_size(contact, last);

		if (m_config.position_threshold.has_value())
			this->stabilize_position(contact, last);

		if (m_config.orientation_threshold.has_value())
			this->stabilize_orientation(contact, last);

		this->track_lift(index, contact, last);
	}

	/*!
	 * Stops a lifting contact from speeding up or changing direction.
	 *
	 * As a finger lifts off, its signal fades and its center moves. Without this, that
	 * shows up as a jump right before the lift.
	 *
	 * @param[in] index The index of the contact.
	 * @param[in,out] current The contact to stabilize.
	 * @param[in] last The contact to compare against.
	 */
	void stabilize_lift(const usize index, Contact<T> &current, const Contact<T> &last) const
	{
		if (!m_config.lift_threshold.has_value())
			return;

		const auto it = m_lift.find(index);

		if (it == m_lift.cend())
			return;

		const LiftState &state = it->second;
		const T threshold = m_config.lift_threshold.value();

		const bool falling = current.amplitude < last.amplitude;
		const bool weak = current.amplitude < state.peak * threshold;

		if (!falling || !weak)
			return;

		const Vector2<T> delta = current.mean - last.mean;

		// Don't allow changing direction, or starting to move.
		if (state.move.isZero() || delta.dot(state.move) <= 0) {
			current.mean = last.mean;
			return;
		}

		// Don't allow speeding up.
		const T length = delta.hypotNorm();
		const T limit = state.move.hypotNorm();

		if (length > limit)
			current.mean = last.mean + (delta * (limit / length));
	}

	/*!
	 * Updates the state used for detecting whether a contact is being lifted.
	 *
	 * @param[in] index The index of the contact.
	 * @param[in] current The stabilized contact.
	 * @param[in] last The contact in the last frame.
	 */
	void track_lift(const usize index, const Contact<T> &current, const Contact<T> &last)
	{
		if (!m_config.lift_threshold.has_value())
			return;

		const auto it = m_lift.find(index);

		LiftState state = it == m_lift.cend()
		                          ? LiftState {current.amplitude, Vector2<T>::Zero()}
		                          : it->second;

		const Vector2<T> move = current.mean - last.mean;

		state.peak = std::max(state.peak, current.amplitude);

		if (!move.isZero())
			state.move = move;

		m_lift_next.insert_or_assign(index, state);
	}

	/*!
	 * Stabilizes the size of the contact.
	 *
	 * @param[in,out] current The contact to stabilize.
	 * @param[in] last The contact to compare against.
	 */
	void stabilize_size(Contact<T> &current, const Contact<T> &last) const
	{
		if (!m_config.size_threshold.has_value())
			return;

		const Vector2<T> thresh = m_config.size_threshold.value();
		const Vector2<T> delta = (current.size - last.size).cwiseAbs();

		/*
		 * If the size is increasing too slow, discard the change.
		 * If the size is increasing too fast, mark it as unstable (we can't stabilize it).
		 * Otherwise, don't change the size.
		 */

		if (delta.x() < thresh.x())
			current.size.x() = last.size.x();
		else if (delta.x() > thresh.y())
			current.stable = false;

		if (delta.y() < thresh.x())
			current.size.y() = last.size.y();
		else if (delta.y() > thresh.y())
			current.stable = false;
	}

	/*!
	 * Stabilizes the position of the contact.
	 *
	 * @param[in,out] current The contact to stabilize.
	 * @param[in] last The contact to compare against.
	 */
	void stabilize_position(Contact<T> &current, const Contact<T> &last) const
	{
		if (!m_config.position_threshold.has_value())
			return;

		const Vector2<T> thresh = m_config.position_threshold.value();

		const Vector2<T> delta = current.mean - last.mean;
		const T distance = std::hypot(delta.x(), delta.y());

		/*
		 * If the contact is moving too slow, discard the position change.
		 * If the contact is moving too fast, mark it as unstable (we can't stabilize it).
		 * Otherwise, don't change the position.
		 */

		if (distance < thresh.x())
			current.mean = last.mean;
		else if (distance > thresh.y())
			current.stable = false;
	}

	void stabilize_orientation(Contact<T> &current, const Contact<T> &last) const
	{
		if (!m_config.orientation_threshold.has_value())
			return;

		const T aspect = current.size.maxCoeff() / current.size.minCoeff();

		/*
		 * If the aspect ratio is too small, the orientation cannot be determined
		 * in a stable way. To prevent errors, we set it to 0 in this case.
		 *
		 * TODO: Check if there is a better way to signal this (make orientation optional,
		 * and / or applying the last stable value).
		 */
		if (aspect < 1.1) {
			current.orientation = 0;
			return;
		}

		const Vector2<T> thresh = m_config.orientation_threshold.value();

		const T max = current.normalized ? casts::to<T>(1) : gsl::narrow_cast<T>(M_PI);

		// The angle difference in both directions.
		const T d1 = std::abs(current.orientation - last.orientation);
		const T d2 = max - d1;

		// Pick the smaller difference to properly handle going from 0° to 179°.
		const T delta = std::min(d1, d2);

		/*
		 * If the angle is changing too slow, discard the orientation change.
		 * If the angle is changing too fast, mark it as unstable (we can't stabilize it).
		 * Otherwise, don't change the orientation.
		 */

		if (delta < thresh.x())
			current.orientation = last.orientation;
		else if (delta > thresh.y())
			current.stable = false;
	}
};

} // namespace iptsd::contacts::stability

#endif // IPTSD_CONTACTS_STABILITY_STABILIZER_HPP
