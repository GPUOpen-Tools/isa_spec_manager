/*
 * Copyright (c) 2025 Advanced Micro Devices, Inc. All rights reserved.
 */
// C++ libraries.
#include <vector>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <utility>

// Local libraries.
#include "amdisa_tests.h"
#include "amdisa/isa_decoder.h"
#include "amdisa_utility.h"
#include "catch.hpp"

// Define machine code to assembly code mapping for different architectures.
static void GetTestCaseSingle(const amdisa::GpuArchitecture architecture,
    uint32_t& machine_code, std::string& instruction_name)
{
    machine_code = 0x80000002;
    instruction_name = "S_ADD_U32";
    if (architecture == amdisa::GpuArchitecture::kRdna4 ||
        architecture == amdisa::GpuArchitecture::kCdna5)
    {
        instruction_name = "S_ADD_CO_U32";
    }
}

static void GetTestCaseStream(const amdisa::GpuArchitecture architecture,
    std::vector<uint32_t>& machine_code_stream, std::string& instruction_name)
{
    machine_code_stream = { 0x801FFF1F, 0x00000000 };
    instruction_name = "S_ADD_U32";
    if (architecture == amdisa::GpuArchitecture::kRdna4 ||
        architecture == amdisa::GpuArchitecture::kCdna5)
    {
        instruction_name = "S_ADD_CO_U32";
    }
}

TEST_CASE("Test to decode of a single instruction name", "[isa_decoder][text][single][name]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    REQUIRE(decoder.Initialize(config.GetXmlPath(), msg));

    amdisa::InstructionInfo info;
    REQUIRE(decoder.DecodeInstruction("S_MOV_B32", info, msg));
    REQUIRE(info.instruction_name == "S_MOV_B32");
}

TEST_CASE("Test to decode of a single instruction binary", "[isa_decoder][binary][single]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    REQUIRE(decoder.Initialize(config.GetXmlPath(), msg));

    const auto kArchitecture = decoder.GetArchitecture();
    REQUIRE(kArchitecture != amdisa::GpuArchitecture::kUnknown);

    uint32_t machine_code = 0;
    std::string expected_instruction_name;
    GetTestCaseSingle(kArchitecture, machine_code, expected_instruction_name);

    amdisa::InstructionInfoBundle info;
    REQUIRE(decoder.DecodeInstruction(machine_code, info, msg));
    REQUIRE(info.bundle[0].instruction_name == expected_instruction_name);
}

TEST_CASE("Test to decode of an instruction stream", "[isa_decoder][binary][stream]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    REQUIRE(decoder.Initialize(config.GetXmlPath(), msg));

    const auto kArchitecture = decoder.GetArchitecture();
    REQUIRE(kArchitecture != amdisa::GpuArchitecture::kUnknown);

    std::vector<uint32_t> machine_code_stream;
    std::string expected_instruction_name;
    GetTestCaseStream(kArchitecture, machine_code_stream, expected_instruction_name);

    std::vector<amdisa::InstructionInfoBundle> info_stream;
    REQUIRE(decoder.DecodeInstructionStream(machine_code_stream, info_stream, msg));
    REQUIRE(info_stream[0].bundle[0].instruction_name == expected_instruction_name);
}

TEST_CASE("Test utility strip function", "[utils]")
{
    REQUIRE(amdisa::AmdIsaUtility::Strip("  Hello World  ") == "Hello World");
    REQUIRE(amdisa::AmdIsaUtility::Strip("    Leading spaces") == "Leading spaces");
    REQUIRE(amdisa::AmdIsaUtility::Strip("Trailing spaces    ") == "Trailing spaces");
    REQUIRE(amdisa::AmdIsaUtility::Strip("\t\n  Mixed whitespace \n\r\t") == "Mixed whitespace");
    REQUIRE(amdisa::AmdIsaUtility::Strip("NoSpaces") == "NoSpaces");
    REQUIRE(amdisa::AmdIsaUtility::Strip("") == "");
    REQUIRE(amdisa::AmdIsaUtility::Strip("    ") == "");
    REQUIRE(amdisa::AmdIsaUtility::Strip("") == "");
    REQUIRE(amdisa::AmdIsaUtility::Strip("\n\t\r") == "");
    REQUIRE(amdisa::AmdIsaUtility::Strip("A") == "A");
    REQUIRE(amdisa::AmdIsaUtility::Strip(" ") == "");
    REQUIRE(amdisa::AmdIsaUtility::Strip("  Middle   Spaces  ") == "Middle   Spaces");
    REQUIRE(amdisa::AmdIsaUtility::Strip(" \t \n !@#$%^&*() \n \r ") == "!@#$%^&*()");
}

TEST_CASE("Test to decode of an instruction stream (using in-memory XML)", "[isa_decoder][single][membuf]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    std::ifstream      file(config.GetXmlPath(), std::ios::binary);
    REQUIRE(file.is_open());

    file.seekg(0, std::ios::end);
    std::streampos filesz = file.tellg();
    file.seekg(0, std::ios::beg);

    auto buf = std::make_unique<char[]>(filesz);
    file.read(buf.get(), filesz);
    file.close();

    REQUIRE(decoder.Initialize(buf.get(), filesz, msg));

    const auto kArchitecture = decoder.GetArchitecture();
    REQUIRE(kArchitecture != amdisa::GpuArchitecture::kUnknown);

    std::vector<uint32_t> machine_code_stream;
    std::string expected_instruction_name;
    GetTestCaseStream(kArchitecture, machine_code_stream, expected_instruction_name);

    std::vector<amdisa::InstructionInfoBundle> info_stream;
    REQUIRE(decoder.DecodeInstructionStream(machine_code_stream, info_stream, msg));
    REQUIRE(info_stream[0].bundle[0].instruction_name == expected_instruction_name);
}

// Reads the whole user specified spec file into memory.
static bool ReadSpecFile(std::string& content)
{
    TestConfig&   config = TestConfig::getInstance();
    std::ifstream file(config.GetXmlPath(), std::ios::binary);
    if (file.is_open())
    {
        content.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    return !content.empty();
}

// Widens every binary encoding identifier to 128 bits by setting its bit 127, while preserving its low 64 bits.
static std::string WidenEncodingIdentifiers(const std::string& xml)
{
    static const std::string kIdentifierOpen  = "<EncodingIdentifier Radix=\"2\">";
    static const std::string kIdentifierClose = "</EncodingIdentifier>";
    static const size_t      kWideBitCount    = 128;

    std::string widened;
    widened.reserve(xml.size() * 2);
    size_t current_pos = 0;
    size_t open_pos    = xml.find(kIdentifierOpen);
    while (open_pos != std::string::npos)
    {
        const size_t value_pos = open_pos + kIdentifierOpen.size();
        const size_t close_pos = xml.find(kIdentifierClose, value_pos);
        if (close_pos == std::string::npos)
        {
            break;
        }

        const std::string value = xml.substr(value_pos, close_pos - value_pos);
        widened.append(xml, current_pos, value_pos - current_pos);
        if (value.size() < kWideBitCount)
        {
            widened.append("1");
            widened.append(kWideBitCount - 1 - value.size(), '0');
        }

        widened.append(value);
        current_pos = close_pos;
        open_pos    = xml.find(kIdentifierOpen, close_pos);
    }

    widened.append(xml, current_pos, std::string::npos);
    return widened;
}

// Rewrites every binary encoding identifier as a hexadecimal one with a "0x" prefix (low 64 bits).
static std::string HexifyEncodingIdentifiers(const std::string& xml)
{
    static const std::string kIdentifierOpen    = "<EncodingIdentifier Radix=\"2\">";
    static const std::string kHexIdentifierOpen = "<EncodingIdentifier Radix=\"16\">0x";
    static const std::string kIdentifierClose   = "</EncodingIdentifier>";

    std::string hexified;
    hexified.reserve(xml.size());
    size_t current_pos = 0;
    size_t open_pos    = xml.find(kIdentifierOpen);
    while (open_pos != std::string::npos)
    {
        const size_t value_pos = open_pos + kIdentifierOpen.size();
        const size_t close_pos = xml.find(kIdentifierClose, value_pos);
        if (close_pos == std::string::npos)
        {
            break;
        }

        uint64_t value = 0;
        for (size_t i = value_pos; i < close_pos; ++i)
        {
            value = (value << 1) | (xml[i] == '1' ? 1 : 0);
        }

        std::stringstream hex_value;
        hex_value << std::hex << std::uppercase << value;
        hexified.append(xml, current_pos, open_pos - current_pos);
        hexified.append(kHexIdentifierOpen);
        hexified.append(hex_value.str());
        current_pos = close_pos;
        open_pos    = xml.find(kIdentifierOpen, close_pos);
    }

    hexified.append(xml, current_pos, std::string::npos);
    return hexified;
}

// Machine code below is listed in dword order (dword 0 first) and verified with llvm-objdump --mcpu=gfx950.
TEST_CASE("Test to decode of CDNA4 F8F6F4 MFMA instructions", "[isa_decoder][binary][cdna4][f8f6f4]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    REQUIRE(decoder.Initialize(config.GetXmlPath(), msg));
    if (decoder.GetArchitecture() != amdisa::GpuArchitecture::kCdna4)
    {
        return;
    }

    // Only the instruction names are checked: with CBSZ/BLGP selecting FP6/FP4 the source register
    // widths reported by the decoder (e.g. v[12:19]) still differ from the hardware (e.g. v[12:15]).
    const std::vector<std::pair<std::vector<uint32_t>, std::string>> kTestCases = {
        {{0xD3AD0000, 0x04521904}, "V_MFMA_F32_16X16X128_F8F6F4"},  // v[0:3], v[4:11], v[12:19], v[20:23]
        {{0xD3AE0000, 0x04823110}, "V_MFMA_F32_32X32X64_F8F6F4"},   // v[0:15], v[16:23], v[24:31], v[32:47]
        {{0xD3AE0438, 0x85A2090C}, "V_MFMA_F32_32X32X64_F8F6F4"},   // v[56:71], v[12:15], v[4:7], v[104:119] cbsz:4 blgp:4
        {{0xD3CC0000, 0x04022510}, "V_MFMA_F32_32X32X8_F16"},       // v[0:15], v[16:17], v[18:19], v[0:15]
    };

    for (const auto& test_case : kTestCases)
    {
        std::vector<amdisa::InstructionInfoBundle> info_stream;
        REQUIRE(decoder.DecodeInstructionStream(test_case.first, info_stream, msg));
        REQUIRE(info_stream.size() == 1);
        REQUIRE(info_stream[0].bundle[0].instruction_name == test_case.second);
    }

    // Stream that mixes an F8F6F4 MFMA with other 64-bit VOP3/VOP3P instructions.
    const std::vector<uint32_t>                kMixedStream = {0xD3AD0000, 0x04521904, 0xD1C30000, 0x040E0501, 0xD3CC0000, 0x04022510};
    std::vector<amdisa::InstructionInfoBundle> info_stream;
    REQUIRE(decoder.DecodeInstructionStream(kMixedStream, info_stream, msg));
    REQUIRE(info_stream.size() == 3);
    REQUIRE(info_stream[0].bundle[0].instruction_name == "V_MFMA_F32_16X16X128_F8F6F4");
    REQUIRE(info_stream[1].bundle[0].instruction_name == "V_MAD_U32_U24");
    REQUIRE(info_stream[2].bundle[0].instruction_name == "V_MFMA_F32_32X32X8_F16");
}

TEST_CASE("Test to decode of CDNA4 scaled F8F6F4 MFMA instructions without aborting", "[isa_decoder][binary][cdna4][f8f6f4]")
{
    amdisa::IsaDecoder decoder;
    std::string        msg;
    TestConfig&        config = TestConfig::getInstance();
    REQUIRE(decoder.Initialize(config.GetXmlPath(), msg));
    if (decoder.GetArchitecture() != amdisa::GpuArchitecture::kCdna4)
    {
        return;
    }

    // ENC_VOP3PX2 (128 bits) is identified by fields beyond bit 63, which the decoder cannot represent yet.
    // Decoding must either produce the scaled MFMA or fail with an error message, but never abort or misdecode.
    const std::vector<std::pair<std::vector<uint32_t>, std::string>> kTestCases = {
        {{0xD3AC0000, 0x00023318, 0xD3AD0800, 0x04521904}, "V_MFMA_SCALE_F32_16X16X128_F8F6F4"},
        {{0xD3AC0000, 0x0002491C, 0xD3AE0C38, 0x85A2090C}, "V_MFMA_SCALE_F32_32X32X64_F8F6F4"},
    };

    for (const auto& test_case : kTestCases)
    {
        std::vector<amdisa::InstructionInfoBundle> info_stream;
        msg.clear();
        if (decoder.DecodeInstructionStream(test_case.first, info_stream, msg))
        {
            REQUIRE(info_stream.size() == 1);
            REQUIRE(info_stream[0].bundle[0].instruction_name == test_case.second);
        }
        else
        {
            REQUIRE(!msg.empty());
        }
    }
}

TEST_CASE("Test to decode of an instruction stream with encoding identifiers wider than 64 bits (using in-memory XML)",
          "[isa_decoder][binary][stream][membuf]")
{
    std::string xml;
    REQUIRE(ReadSpecFile(xml));
    const std::string kWideXml = WidenEncodingIdentifiers(xml);
    REQUIRE(kWideXml.size() > xml.size());

    // The low 64 bits of the identifiers are unchanged, hence decoding must be unaffected.
    amdisa::IsaDecoder decoder;
    std::string        msg;
    REQUIRE(decoder.Initialize(kWideXml.c_str(), kWideXml.size(), msg));

    const auto kArchitecture = decoder.GetArchitecture();
    REQUIRE(kArchitecture != amdisa::GpuArchitecture::kUnknown);

    std::vector<uint32_t> machine_code_stream;
    std::string           expected_instruction_name;
    GetTestCaseStream(kArchitecture, machine_code_stream, expected_instruction_name);

    std::vector<amdisa::InstructionInfoBundle> info_stream;
    REQUIRE(decoder.DecodeInstructionStream(machine_code_stream, info_stream, msg));
    REQUIRE(info_stream[0].bundle[0].instruction_name == expected_instruction_name);
}

TEST_CASE("Test to decode of an instruction stream with hexadecimal encoding identifiers (using in-memory XML)",
          "[isa_decoder][binary][stream][membuf]")
{
    std::string xml;
    REQUIRE(ReadSpecFile(xml));
    const std::string kHexXml = HexifyEncodingIdentifiers(xml);
    REQUIRE(kHexXml.find("Radix=\"16\">0x") != std::string::npos);

    // Same identifier values, written as "0x"-prefixed hexadecimal: decoding must be unaffected.
    amdisa::IsaDecoder decoder;
    std::string        msg;
    REQUIRE(decoder.Initialize(kHexXml.c_str(), kHexXml.size(), msg));

    const auto kArchitecture = decoder.GetArchitecture();
    REQUIRE(kArchitecture != amdisa::GpuArchitecture::kUnknown);

    std::vector<uint32_t> machine_code_stream;
    std::string           expected_instruction_name;
    GetTestCaseStream(kArchitecture, machine_code_stream, expected_instruction_name);

    std::vector<amdisa::InstructionInfoBundle> info_stream;
    REQUIRE(decoder.DecodeInstructionStream(machine_code_stream, info_stream, msg));
    REQUIRE(info_stream[0].bundle[0].instruction_name == expected_instruction_name);
}
