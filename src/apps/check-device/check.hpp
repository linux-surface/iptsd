// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_APPS_CHECK_DEVICE_CHECK_HPP
#define IPTSD_APPS_CHECK_DEVICE_CHECK_HPP

#include <common/error.hpp>
#include <common/types.hpp>
#include <core/linux/device/sysfs.hpp>
#include <ipts/device.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

namespace iptsd::apps::check {
namespace impl {

enum class CheckError : u8 {
	WrongDeviceType,
};

inline std::string_view format_as(CheckError err)
{
	switch (err) {
	case CheckError::WrongDeviceType:
		return "apps: check-device: The device has the wrong type!";
	default:
		return "Invalid error code!";
	}
}

} // namespace impl

using Error = impl::CheckError;

/*!
 * Checks if a hidraw device node belongs to an IPTS device.
 *
 * This only looks at the HID descriptor and the IDs that the kernel exposes via sysfs.
 * It does not open the device node and does not communicate with the device, so it
 * cannot block on a device that does not respond. This is important because it runs
 * from a udev rule for every hidraw device in the system.
 *
 * @param[in] path The path to the hidraw device node.
 * @param[in] type The type of device to look for, or any type if not set.
 * @return The type of the IPTS device.
 */
inline ipts::Device::Type check(const std::filesystem::path &path,
                                const std::optional<ipts::Device::Type> type)
{
	const auto device = std::make_shared<core::linux::device::Sysfs>(path);

	// Throws if the device is not an IPTS device.
	const ipts::Device ipts {device};
	const ipts::Device::Type actual = ipts.type();

	if (type.has_value() && actual != type.value())
		throw common::Error<Error::WrongDeviceType> {};

	return actual;
}

} // namespace iptsd::apps::check

#endif // IPTSD_APPS_CHECK_DEVICE_CHECK_HPP
