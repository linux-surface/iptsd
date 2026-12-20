// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef IPTSD_CORE_LINUX_DEVICE_SYSFS_HPP
#define IPTSD_CORE_LINUX_DEVICE_SYSFS_HPP

#include "../errors.hpp"
#include "../syscalls.hpp"
#include "errors.hpp"

#include <common/error.hpp>
#include <common/file.hpp>
#include <common/types.hpp>
#include <hid/device.hpp>

#include <fmt/format.h>
#include <gsl/gsl>

#include <sys/stat.h>
#include <sys/sysmacros.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace iptsd::core::linux::device {

/*!
 * A HID device that only provides the information exposed by the kernel via sysfs.
 *
 * Unlike @ref Hidraw, this does not open the hidraw device node and does not communicate
 * with the device at all. It can be used to check what kind of device a hidraw node belongs
 * to without the risk of blocking on a device that does not respond.
 *
 * Reading data and getting or setting feature reports is not supported.
 */
class Sysfs : public hid::Device {
protected:
	std::filesystem::path m_path {};

	u16 m_vendor = 0;
	u16 m_product = 0;

	std::vector<u8> m_desc {};

public:
	/*!
	 * Looks up the HID device of a hidraw device node in sysfs.
	 *
	 * @param[in] path The path to the hidraw device node (e.g. /dev/hidraw0).
	 */
	explicit Sysfs(const std::filesystem::path &path) : m_path {path}
	{
		struct stat st {};

		if (::stat(path.c_str(), &st) == -1) {
			throw common::Error<core::linux::Error::SyscallOpenFailed> {
				path.c_str(),
				syscalls::impl::last_error(),
			};
		}

		if (!S_ISCHR(st.st_mode))
			throw common::Error<Error::NotACharDevice> {path.c_str()};

		/*
		 * /sys/dev/char/<major>:<minor> links to the hidraw class device,
		 * its "device" link points to the HID device it belongs to.
		 */
		const std::string devnum =
			fmt::format("{}:{}", major(st.st_rdev), minor(st.st_rdev));
		const std::filesystem::path sysfs =
			std::filesystem::path {"/sys/dev/char"} / devnum / "device";

		this->read_hid_id(sysfs / "uevent");

		// The kernel exposes the same (fixed up) descriptor here that HIDIOCGRDESC returns.
		const std::filesystem::path desc = sysfs / "report_descriptor";

		m_desc = common::read_all_bytes(desc);
		if (m_desc.empty())
			throw common::Error<Error::InvalidDescriptor> {desc.c_str()};
	}

	/*!
	 * The "name", aka. the path of the hidraw device node.
	 */
	std::string_view name() override
	{
		return m_path.c_str();
	}

	/*!
	 * The vendor ID of the device.
	 */
	u16 vendor() override
	{
		return m_vendor;
	}

	/*!
	 * The product ID of the device.
	 */
	u16 product() override
	{
		return m_product;
	}

	/*!
	 * The binary HID descriptor of the device.
	 */
	gsl::span<u8> raw_descriptor() override
	{
		return gsl::span<u8> {m_desc};
	}

	/*!
	 * Reading from the device is not supported.
	 */
	usize read(gsl::span<u8> /* unused */) override
	{
		throw common::Error<Error::NotSupported> {};
	}

	/*!
	 * Getting feature reports is not supported.
	 */
	void get_feature(gsl::span<u8> /* unused */) override
	{
		throw common::Error<Error::NotSupported> {};
	}

	/*!
	 * Setting feature reports is not supported.
	 */
	void set_feature(const gsl::span<u8> /* unused */) override
	{
		throw common::Error<Error::NotSupported> {};
	}

private:
	/*!
	 * Reads vendor and product ID from the HID_ID entry of the uevent file.
	 *
	 * The entry has the format HID_ID=<bus>:<vendor>:<product>, with all values in hex.
	 *
	 * @param[in] path The path to the uevent file of the HID device.
	 */
	void read_hid_id(const std::filesystem::path &path)
	{
		const std::string prefix = "HID_ID=";

		std::ifstream ifs {path};
		std::string line {};

		while (std::getline(ifs, line)) {
			if (line.rfind(prefix, 0) != 0)
				continue;

			const std::string value = line.substr(prefix.size());

			const usize first = value.find(':');
			const usize second = value.find(':', first + 1);

			if (first == std::string::npos || second == std::string::npos)
				break;

			try {
				const std::string vendor =
					value.substr(first + 1, second - first - 1);
				const std::string product = value.substr(second + 1);

				m_vendor = gsl::narrow<u16>(std::stoul(vendor, nullptr, 16));
				m_product = gsl::narrow<u16>(std::stoul(product, nullptr, 16));
			} catch (const std::exception & /* unused */) {
				break;
			}

			return;
		}

		throw common::Error<Error::InvalidHidId> {path.c_str()};
	}
};

} // namespace iptsd::core::linux::device

#endif // IPTSD_CORE_LINUX_DEVICE_SYSFS_HPP
