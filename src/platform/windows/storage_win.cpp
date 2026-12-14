#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "platform/windows/win_internal.h"
#include "util/format.h"
#include "util/strings.h"
#include "util/win_utf8.h"

namespace sysinfo::win {
namespace {

struct UniqueHandle {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~UniqueHandle() {
        if (h != INVALID_HANDLE_VALUE && h != nullptr) {
            ::CloseHandle(h);
        }
    }
};

std::string read_descriptor_string(const uint8_t* buf, DWORD buf_size, DWORD offset) {
    if (offset == 0 || offset >= buf_size) {
        return {};
    }
    const char* start = reinterpret_cast<const char*>(buf + offset);
    const std::size_t max_len = static_cast<std::size_t>(buf_size - offset);
    std::size_t len = 0;
    while (len < max_len && start[len] != '\0') {
        ++len;
    }
    return clean_string(std::string_view(start, len));
}

std::string bus_type_name(STORAGE_BUS_TYPE bus) {
    switch (bus) {
        case BusTypeNvme:
            return "NVMe";
        case BusTypeSata:
        case BusTypeAta:
            return "SATA";
        case BusTypeUsb:
            return "USB";
        case BusTypeSd:
            return "SD";
        case BusTypeMmc:
            return "eMMC";
        case BusTypeRAID:
            return "RAID";
        case BusTypeSas:
            return "SAS";
        case BusTypeScsi:
            return "SCSI";
        default:
            return "Other";
    }
}

std::string combine_vendor_product(const std::string& vendor, const std::string& product) {
    if (vendor.empty()) {
        return product;
    }
    if (product.empty()) {
        return vendor;
    }
    if (icontains(product, vendor)) {
        return product;
    }
    return vendor + " " + product;
}

}  // namespace

std::vector<Disk> read_disks() {
    std::vector<Disk> disks;

    for (int i = 0; i < 32; ++i) {
        const std::wstring path = L"\\\\.\\PhysicalDrive" + std::to_wstring(i);
        UniqueHandle dev{::CreateFileW(path.c_str(),
                                       0,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       nullptr,
                                       OPEN_EXISTING,
                                       0,
                                       nullptr)};
        if (dev.h == INVALID_HANDLE_VALUE) {
            continue;
        }

        Disk disk;

        // 1. StorageDeviceProperty
        STORAGE_PROPERTY_QUERY query{};
        query.PropertyId = StorageDeviceProperty;
        query.QueryType = PropertyStandardQuery;
        std::vector<uint8_t> prop_buf(4096, 0);
        DWORD bytes_ret = 0;
        if (::DeviceIoControl(dev.h,
                              IOCTL_STORAGE_QUERY_PROPERTY,
                              &query,
                              sizeof(query),
                              prop_buf.data(),
                              static_cast<DWORD>(prop_buf.size()),
                              &bytes_ret,
                              nullptr) != 0 &&
            bytes_ret >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
            const auto* desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(prop_buf.data());
            const std::string vendor =
                read_descriptor_string(prop_buf.data(), bytes_ret, desc->VendorIdOffset);
            const std::string product =
                read_descriptor_string(prop_buf.data(), bytes_ret, desc->ProductIdOffset);
            disk.model = Field::clean(combine_vendor_product(vendor, product));
            disk.serial = Field::clean(
                read_descriptor_string(prop_buf.data(), bytes_ret, desc->SerialNumberOffset));
            disk.firmware = Field::clean(
                read_descriptor_string(prop_buf.data(), bytes_ret, desc->ProductRevisionOffset));
            disk.bus = Field::of(bus_type_name(desc->BusType));
        }

        // 2. StorageDeviceSeekPenaltyProperty
        STORAGE_PROPERTY_QUERY seek_query{};
        seek_query.PropertyId = StorageDeviceSeekPenaltyProperty;
        seek_query.QueryType = PropertyStandardQuery;
        DEVICE_SEEK_PENALTY_DESCRIPTOR seek_desc{};
        DWORD seek_ret = 0;
        if (::DeviceIoControl(dev.h,
                              IOCTL_STORAGE_QUERY_PROPERTY,
                              &seek_query,
                              sizeof(seek_query),
                              &seek_desc,
                              sizeof(seek_desc),
                              &seek_ret,
                              nullptr) != 0 &&
            seek_ret >= sizeof(DEVICE_SEEK_PENALTY_DESCRIPTOR)) {
            disk.media = seek_desc.IncursSeekPenalty ? Field::of("HDD") : Field::of("SSD");
        } else {
            disk.media = Field::na("not reported");
        }

        // 3. Capacity via IOCTL_DISK_GET_DRIVE_GEOMETRY_EX
        // Buffer slightly larger than DISK_GEOMETRY_EX to accommodate trailing partition/detection data
        std::vector<uint8_t> geom_buf(256, 0);
        DWORD geom_ret = 0;
        if (::DeviceIoControl(dev.h,
                              IOCTL_DISK_GET_DRIVE_GEOMETRY_EX,
                              nullptr,
                              0,
                              geom_buf.data(),
                              static_cast<DWORD>(geom_buf.size()),
                              &geom_ret,
                              nullptr) != 0 &&
            geom_ret >= sizeof(DISK_GEOMETRY_EX)) {
            const auto* geom = reinterpret_cast<const DISK_GEOMETRY_EX*>(geom_buf.data());
            if (geom->DiskSize.QuadPart > 0) {
                const uint64_t bytes = static_cast<uint64_t>(geom->DiskSize.QuadPart);
                disk.capacity = Field::of(
                    format_bytes_si(bytes) + " (" + format_bytes_iec(bytes) + ")");
            }
        }

        disks.push_back(std::move(disk));
    }

    return disks;
}

std::vector<Volume> read_volumes() {
    std::vector<Volume> volumes;

    const DWORD needed = ::GetLogicalDriveStringsW(0, nullptr);
    if (needed == 0) {
        return volumes;
    }

    std::vector<wchar_t> buf(static_cast<std::size_t>(needed) + 1, L'\0');
    const DWORD written = ::GetLogicalDriveStringsW(needed, buf.data());
    if (written == 0) {
        return volumes;
    }

    DWORD old_err_mode = 0;
    const BOOL mode_changed = ::SetThreadErrorMode(SEM_FAILCRITICALERRORS, &old_err_mode);

    const wchar_t* p = buf.data();
    while (*p != L'\0') {
        const std::wstring root(p);
        p += root.size() + 1;

        const UINT drive_type = ::GetDriveTypeW(root.c_str());
        if (drive_type == DRIVE_REMOTE || drive_type == DRIVE_NO_ROOT_DIR ||
            drive_type == DRIVE_UNKNOWN) {
            continue;
        }

        wchar_t label_buf[MAX_PATH + 1] = {};
        wchar_t fs_buf[MAX_PATH + 1] = {};
        const BOOL vol_ok = ::GetVolumeInformationW(
            root.c_str(),
            label_buf,
            MAX_PATH + 1,
            nullptr,
            nullptr,
            nullptr,
            fs_buf,
            MAX_PATH + 1);

        if (drive_type == DRIVE_CDROM && vol_ok == 0) {
            continue;
        }

        ULARGE_INTEGER free_avail{};
        ULARGE_INTEGER total_bytes{};
        ULARGE_INTEGER total_free{};
        const BOOL space_ok = ::GetDiskFreeSpaceExW(
            root.c_str(), &free_avail, &total_bytes, &total_free);

        if (vol_ok == 0 && space_ok == 0) {
            continue;
        }

        Volume v;
        v.mount = Field::clean(wide_to_utf8(root));
        if (vol_ok != 0) {
            v.label = Field::clean(wide_to_utf8(label_buf));
            v.filesystem = Field::clean(wide_to_utf8(fs_buf));
        }
        if (space_ok != 0) {
            v.size = Field::of(format_bytes_iec(total_bytes.QuadPart));
            v.free = Field::of(format_bytes_iec(free_avail.QuadPart));
        }
        volumes.push_back(std::move(v));
    }

    if (mode_changed != 0) {
        ::SetThreadErrorMode(old_err_mode, nullptr);
    }

    return volumes;
}

}  // namespace sysinfo::win
