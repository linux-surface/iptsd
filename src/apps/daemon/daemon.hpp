// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_APPS_DAEMON_DAEMON_HPP
#define IPTSD_APPS_DAEMON_DAEMON_HPP

#include "stylus.hpp"
#include "touch.hpp"

#include <common/types.hpp>
#include <contacts/contact.hpp>
#include <core/generic/application.hpp>
#include <core/generic/config.hpp>
#include <ipts/samples/button.hpp>
#include <ipts/samples/stylus.hpp>

#include <spdlog/spdlog.h>

#include <chrono>
#include <vector>

namespace iptsd::apps::daemon {

class Daemon : public core::Application {
private:
	// The touch device.
	std::optional<TouchDevice> m_touch = std::nullopt;

	// The stylus device.
	std::optional<StylusDevice> m_stylus = std::nullopt;

	// The last time the stylus was seen in proximity.
	std::chrono::steady_clock::time_point m_last_proximity {};

public:
	Daemon(const core::Config &config, const core::DeviceInfo &info)
		: core::Application(config, info)
	{
		const bool create_touch =
			(m_info.is_touchscreen() && !m_config.touchscreen_disable) ||
			(m_info.is_touchpad() && !m_config.touchpad_disable);

		if (create_touch)
			m_touch.emplace(config, info);

		if (m_info.is_touchscreen() && !m_config.stylus_disable)
			m_stylus.emplace(config, info);
	}

	void on_start() override
	{
		if (!m_touch.has_value() && m_info.is_touchscreen())
			spdlog::warn("Touchscreen is disabled!");

		if (!m_touch.has_value() && m_info.is_touchpad())
			spdlog::warn("Touchpad is disabled!");

		if (!m_stylus.has_value())
			spdlog::warn("Stylus is disabled!");
	}

protected:
	void on_touch(const std::vector<contacts::Contact<f64>> &contacts) override
	{
		if (!m_touch.has_value())
			return;

		// Enable the touchscreen if it was disabled by a stylus that is no longer active.
		if (m_config.touchscreen_disable_on_stylus && m_stylus.has_value() &&
		    !m_stylus->active() && !m_touch->enabled() && this->holdoff_elapsed())
			m_touch->enable();

		m_touch->update(contacts);
	}

	void on_button(const ipts::samples::Button &button) override
	{
		if (!m_touch.has_value())
			return;

		m_touch->update(button);
	}

	void on_stylus(const ipts::samples::Stylus &stylus) override
	{
		if (!m_stylus.has_value())
			return;

		// Only disable the touchscreen if the stylus is actually in proximity.
		// Samples without proximity must not reset the touch state.
		if (stylus.proximity)
			m_last_proximity = std::chrono::steady_clock::now();

		if (m_config.touchscreen_disable_on_stylus && m_touch.has_value() &&
		    m_touch->enabled() && stylus.proximity)
			m_touch->disable();

		m_stylus->update(stylus);
	}

private:
	/*!
	 * Checks if enough time has passed since the stylus left proximity,
	 * so that the touchscreen can safely be enabled again.
	 *
	 * @return true if the configured holdoff has elapsed.
	 */
	[[nodiscard]] bool holdoff_elapsed() const
	{
		const f64 holdoff = m_config.touchscreen_disable_on_stylus_holdoff;

		if (holdoff <= 0)
			return true;

		const std::chrono::duration<f64, std::milli> elapsed =
			std::chrono::steady_clock::now() - m_last_proximity;

		return elapsed.count() >= holdoff;
	}
};

} // namespace iptsd::apps::daemon

#endif // IPTSD_APPS_DAEMON_DAEMON_HPP
