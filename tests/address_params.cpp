/*******************************************************************************
 *   (c) 2026 Zondax AG
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 ********************************************************************************/

#include <app_mode.h>
#include <gtest/gtest.h>
#include <parser.h>

#include <array>
#include <string>
#include <vector>

namespace {

// A valid ten-field Filecoin message (protocol-0 addresses) with a method
// number taken by FRC-42 exports, whose params are the given CBOR byte string.
std::vector<uint8_t> messageWithByteStringParams(const std::vector<uint8_t> &bytes) {
    static constexpr std::array<uint8_t, 30> prefix = {
        0x8a, 0x00, 0x42, 0x00, 0x00, 0x43, 0x00, 0x96, 0x01, 0x01, 0x44, 0x00, 0x01, 0x86, 0xa0,
        0x19, 0x61, 0xa8, 0x42, 0x00, 0x00, 0x43, 0x00, 0x09, 0xc4, 0x1a, 0x10, 0x00, 0x00, 0x00,
    };
    std::vector<uint8_t> params;
    if (bytes.size() < 24) {
        params.push_back(static_cast<uint8_t>(0x40 + bytes.size()));
    } else {
        params.push_back(0x58);
        params.push_back(static_cast<uint8_t>(bytes.size()));
    }
    params.insert(params.end(), bytes.begin(), bytes.end());

    std::vector<uint8_t> message(prefix.begin(), prefix.end());
    message.push_back(0x58);
    message.push_back(static_cast<uint8_t>(params.size()));
    message.insert(message.end(), params.begin(), params.end());
    return message;
}

// The value of the single params screen, every page joined.
std::string paramsScreen(const std::vector<uint8_t> &bytes) {
    app_mode_reset();
    static std::vector<uint8_t> message;
    message = messageWithByteStringParams(bytes);
    parser_context_t context{};
    context.tx_type = fil_tx;
    EXPECT_EQ(parser_parse(&context, message.data(), message.size()), parser_ok);
    EXPECT_EQ(parser_validate(&context), parser_ok);

    uint8_t numItems = 0;
    EXPECT_EQ(parser_getNumItems(&context, &numItems), parser_ok);

    char key[40] = {};
    char value[300] = {};
    uint8_t pageCount = 0;
    EXPECT_EQ(parser_getItem(&context, numItems - 1, key, sizeof(key), value, sizeof(value), 0, &pageCount), parser_ok);
    EXPECT_EQ(pageCount, 1);
    EXPECT_STREQ(key, "Params |1| ");
    return value;
}

}  // namespace

TEST(AddressParams, CanonicalIdIsShownAsAddress) {
    // 0xe8 0x07 is 1000 in LEB128.
    EXPECT_EQ(paramsScreen({0x00, 0xe8, 0x07}), "f01000");
}

// An ID-shaped blob used to show as "f01" and hide the 19 bytes after the
// first LEB128 number, so two different calls shared one screen.
TEST(AddressParams, IdWithTrailingBytesIsShownAsHex) {
    std::vector<uint8_t> bytes = {0x00, 0x01};
    for (uint8_t i = 0; i < 19; i++) {
        bytes.push_back(0xa0 + i);
    }
    EXPECT_EQ(paramsScreen(bytes), "0001a0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2");
}

TEST(AddressParams, NonMinimalIdIsShownAsHex) {
    // 0x81 0x00 encodes 1, which has the shorter form 0x01.
    EXPECT_EQ(paramsScreen({0x00, 0x81, 0x00}), "008100");
}

TEST(AddressParams, IdAboveInt64MaxIsShownAsHex) {
    EXPECT_EQ(paramsScreen({0x00, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01}),
              "0080808080808080808001");
}

// A long f4 used to be cut at 100 characters, dropping the end of the
// subaddress and the checksum.
TEST(AddressParams, LongDelegatedAddressIsShownInFull) {
    // Namespace 2^35 (11 digits) and a 54-byte subaddress: 2 + 11 + 1 + 93.
    std::vector<uint8_t> bytes = {0x04, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01};
    for (uint8_t i = 0; i < 54; i++) {
        bytes.push_back(i);
    }
    const auto screen = paramsScreen(bytes);
    EXPECT_EQ(screen.size(), 107u);
    EXPECT_EQ(screen.rfind("f434359738368f", 0), 0u);
}
