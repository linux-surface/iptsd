// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_CORE_LINUX_DEVICE_ERRORS_HPP
#define IPTSD_CORE_LINUX_DEVICE_ERRORS_HPP

#include <common/types.hpp>

#include <string_view>

namespace iptsd::core::linux::device {

enum class Error : u8 {
	EndOfData,
	NotACharDevice,
	InvalidDescriptor,
	InvalidHidId,
	NotSupported,
};

inline std::string_view format_as(Error err)
{
	switch (err) {
	case Error::EndOfData:
		return "core: linux: devices: No further data available!";
	case Error::NotACharDevice:
		return "core: linux: devices: {} is not a character device!";
	case Error::InvalidDescriptor:
		return "core: linux: devices: Failed to read HID descriptor from {}!";
	case Error::InvalidHidId:
		return "core: linux: devices: Failed to read HID ID from {}!";
	case Error::NotSupported:
		return "core: linux: devices: Operation not supported on sysfs device!";
	default:
		return "core: linux: devices: Invalid error code!";
	}
}

}; // namespace iptsd::core::linux::device

#endif // IPTSD_CORE_LINUX_DEVICE_ERRORS_HPP
