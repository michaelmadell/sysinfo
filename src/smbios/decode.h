#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "model/report.h"
#include "smbios/parser.h"

namespace sysinfo::smbios {

struct ProcessorSmbios {
    Field socket;
    Field manufacturer;
    Field version;
    Field max_speed;
    Field current_speed;
    Field core_count;
    Field thread_count;
    int sockets = 0;
};

SystemInfo decode_system(const Table& table);
std::vector<BaseboardInfo> decode_baseboards(const Table& table);
BiosInfo decode_bios(const Table& table);
ProcessorSmbios decode_processors(const Table& table);
std::vector<MemoryModule> decode_memory(const Table& table);

std::string chassis_type_name(uint8_t code);
std::string board_type_name(uint8_t code);
std::string memory_type_name(uint8_t code);

}  // namespace sysinfo::smbios
