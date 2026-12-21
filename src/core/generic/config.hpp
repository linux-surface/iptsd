// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_CORE_GENERIC_CONFIG_HPP
#define IPTSD_CORE_GENERIC_CONFIG_HPP

#include "errors.hpp"

#include <common/error.hpp>
#include <common/types.hpp>
#include <contacts/config.hpp>
#include <ipts/parser.hpp>

#include <optional>
#include <string>

namespace iptsd::core {

class Config {
public:
	// [Config]
	bool invert_x = false;
	bool invert_y = false;

	f64 width = 0;
	f64 height = 0;

	// [Touchscreen]
	bool touchscreen_disable = false;
	bool touchscreen_disable_on_palm = false;
	bool touchscreen_disable_on_stylus = false;
	f64 touchscreen_overshoot = 0.5;

	// [Touchpad]
	bool touchpad_disable = false;
	bool touchpad_disable_on_palm = false;
	f64 touchpad_overshoot = 0.5;

	// [Contacts]
	std::string contacts_neutral = "mode";
	f64 contacts_neutral_value = 0;
	f64 contacts_activation_threshold = 40;
	f64 contacts_deactivation_threshold = 36;
	f64 contacts_size_thresh_min = 0.1;
	f64 contacts_size_thresh_max = 0.5;
	f64 contacts_position_thresh_min = 0.04;
	f64 contacts_position_thresh_max = 2;
	f64 contacts_orientation_thresh_min = 1;
	f64 contacts_orientation_thresh_max = 15;
	f64 contacts_lift_thresh = 0;
	f64 contacts_size_min = 0.2;
	f64 contacts_size_max = 2;
	f64 contacts_aspect_min = 1;
	f64 contacts_aspect_max = 2.5;
	usize contacts_peak_suppression_radius = 0;
	f64 contacts_peak_suppression_factor = 0;

	// [Stylus]
	bool stylus_disable = false;
	f64 stylus_tip_distance = 0;

	// [DFT]
	usize dft_position_min_amp = 50;
	usize dft_position_min_mag = 2000;
	f64 dft_position_exp = -0.7;
	usize dft_button_min_mag = 1000;
	// Minimum normalized alignment between the position and button signal
	// (val / (|P| * |B|), in the range [-1, 1]) required to decide between
	// eraser (positive) and side button (negative). Frames below this
	// threshold keep the previous state. A value of 0 reduces this to the
	// old sign-only decision.
	f64 dft_button_min_ratio = 0.5;
	usize dft_freq_min_mag = 10000;
	usize dft_tilt_min_mag = 10000;
	usize dft_mpp2_button_min_mag = 50000;
	// Minimum relative difference between the two MPP v2 button magnitudes,
	// |mag_4 - mag_5| / (mag_4 + mag_5), required to decide whether a button
	// is held. Frames below this threshold stay undecided. A value of 0
	// restores the old behavior of picking whichever magnitude is larger.
	f64 dft_mpp2_button_min_ratio = 0.2;
	usize dft_mpp2_contact_min_mag = 50000;
	f64 dft_tilt_distance = 0.6;
	bool dft_allow_split_events = false;

public:
	/*!
	 * Generates a configuration object for the contact detection library.
	 *
	 * @return A config object for contact detection using doubles.
	 */
	[[nodiscard]] contacts::Config<f64> contacts() const
	{
		contacts::Config<f64> config {};

		const f64 athresh = this->contacts_activation_threshold;
		const f64 dthresh = this->contacts_deactivation_threshold;

		config.detection.normalize = true;
		config.detection.activation_threshold = athresh / 255.0;
		config.detection.deactivation_threshold = dthresh / 255.0;

		using contacts::detection::neutral::Algorithm;

		if (this->contacts_neutral == "mode")
			config.detection.neutral_value_algorithm = Algorithm::MODE;
		else if (this->contacts_neutral == "average")
			config.detection.neutral_value_algorithm = Algorithm::AVERAGE;
		else if (this->contacts_neutral == "constant")
			config.detection.neutral_value_algorithm = Algorithm::CONSTANT;
		else
			throw common::Error<Error::InvalidNeutralValueAlgorithm> {};

		const f64 nval_offset = this->contacts_neutral_value;

		config.detection.neutral_value_offset = nval_offset / 255.0;
		config.detection.neutral_value_backoff = 16; // TODO: config option

		config.detection.peak_suppression_factor = this->contacts_peak_suppression_factor;
		config.detection.peak_suppression_radius = this->contacts_peak_suppression_radius;

		const f64 diagonal = std::hypot(this->width, this->height);

		config.validation.track_validity = true;
		config.validation.size_limits = Vector2<f64> {
			this->contacts_size_min / diagonal,
			this->contacts_size_max / diagonal,
		};
		config.validation.aspect_limits = Vector2<f64> {
			this->contacts_aspect_min,
			this->contacts_aspect_max,
		};

		config.stability.size_threshold = Vector2<f64> {
			this->contacts_size_thresh_min / diagonal,
			this->contacts_size_thresh_max / diagonal,
		};
		config.stability.position_threshold = Vector2<f64> {
			this->contacts_position_thresh_min / diagonal,
			this->contacts_position_thresh_max / diagonal,
		};
		config.stability.orientation_threshold = Vector2<f64> {
			this->contacts_orientation_thresh_min / 180,
			this->contacts_orientation_thresh_max / 180,
		};

		if (this->contacts_lift_thresh > 0)
			config.stability.lift_threshold = this->contacts_lift_thresh;

		return config;
	}
};

} // namespace iptsd::core

#endif // IPTSD_CORE_GENERIC_CONFIG_HPP
