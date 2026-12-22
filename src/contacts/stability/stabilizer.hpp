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
		T peak {};

		// The last non-zero movement of the contact.
		Vector2<T> move;
	};

	// The lift detection state of every contact.
	std::map<usize, LiftState> m_lift {};

	// Where the contacts that have not left their slop yet first appeared, by index.
	std::map<usize, Vector2<T>> m_anchors {};

public:
	explicit Stabilizer(Config<T> config) : m_config {std::move(config)} {};

	/*!
	 * Resets the stabilizer by clearing the stored previous frames.
	 */
	void reset()
	{
		m_last.clear();
		m_lift.clear();
		m_anchors.clear();
	}

	/*!
	 * Stabilizes all contacts of a frame.
	 *
	 * @param[in,out] frame The list of contacts to stabilize.
	 */
	void stabilize(std::vector<Contact<T>> &frame)
	{
		// Stabilize contacts
		for (Contact<T> &contact : frame)
			this->stabilize_contact(contact);

		if (m_config.position_slop.has_value())
			this->apply_slop(frame, m_config.position_slop.value());

		m_last.clear();

		// Save a copy of the new data
		std::copy(frame.begin(), frame.end(), std::back_inserter(m_last));
	}

private:
	/*!
	 * Keeps new contacts where they first appeared until they have moved out of the slop.
	 *
	 * While a finger lands, the area it covers grows and its center shifts, by more than
	 * applications allow a tap to move. Holding the position until the contact has clearly
	 * moved turns that shift into no movement at all, without delaying anything.
	 *
	 * @param[in,out] frame The list of contacts to stabilize.
	 * @param[in] slop How far a contact has to move before it leaves the slop, on each axis.
	 */
	void apply_slop(std::vector<Contact<T>> &frame, const Vector2<T> &slop)
	{
		// Forget the contacts that are gone.
		for (auto it = m_anchors.begin(); it != m_anchors.end();) {
			if (Contact<T>::find_in_frame(it->first, frame).has_value())
				++it;
			else
				it = m_anchors.erase(it);
		}

		for (Contact<T> &contact : frame) {
			if (!contact.index.has_value())
				continue;

			const usize index = contact.index.value();

			// A contact that was not in the last frame is new.
			if (!Contact<T>::find_in_frame(index, m_last).has_value())
				m_anchors.insert_or_assign(index, contact.mean);

			const auto anchor = m_anchors.find(index);
			if (anchor == m_anchors.end())
				continue;

			const Vector2<T> delta =
				(contact.mean - anchor->second).array() / slop.array();

			if (std::hypot(delta.x(), delta.y()) < 1)
				contact.mean = anchor->second;
			else
				m_anchors.erase(anchor);
		}
	}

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
			m_lift[index] = {contact.amplitude, Vector2<T>::Zero()};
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

		if (m_config.lift_threshold.has_value()) {
			LiftState &state = m_lift[index];
			const Vector2<T> move = contact.mean - last.mean;

			state.peak = std::max(state.peak, contact.amplitude);

			if (!move.isZero())
				state.move = move;
		}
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
		const T length = std::hypot(delta.x(), delta.y());
		const T limit = std::hypot(state.move.x(), state.move.y());

		if (length > limit)
			current.mean = last.mean + (delta * (limit / length));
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
