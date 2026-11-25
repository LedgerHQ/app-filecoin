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
#include <fil_utils.h>
#include <gtest/gtest.h>
#include <hexutils.h>
#include <parser.h>

#include <cstring>
#include <vector>

namespace {

std::vector<uint8_t> fromHex(const char *hex) {
    std::vector<uint8_t> bytes(strlen(hex) / 2);
    const size_t size = parseHexString(bytes.data(), static_cast<uint16_t>(bytes.size()), hex);
    bytes.resize(size);
    return bytes;
}

bigint_t bigint(const std::vector<uint8_t> &magnitude) {
    bigint_t b{};
    if (magnitude.empty()) {
        return b;
    }
    b.buffer[0] = 0x00;
    memcpy(b.buffer + 1, magnitude.data(), magnitude.size());
    b.len = magnitude.size() + 1;
    return b;
}

}  // namespace

// Gas Limit at the block gas limit (1e10) and Gas Fee Cap = Gas Premium = 1e11
// attoFIL/gas: the message lets the network charge 1000 FIL. Gas Limit used to
// read "FIL 0.00000001" and no screen showed the product.
TEST(FeeDisplay, GasLimitIsGasUnitsAndMaxFeesIsShown) {
    app_mode_reset();
    const auto message = fromHex("8a00420000430096010144000186a01b00000002540be4004600174876e8004600174876e8000040");
    parser_context_t context{};
    context.tx_type = fil_tx;
    ASSERT_EQ(parser_parse(&context, message.data(), message.size()), parser_ok);

    char key[40] = {};
    char value[40] = {};
    uint8_t pageCount = 0;

    ASSERT_EQ(parser_getItem(&context, 3, key, sizeof(key), value, sizeof(value), 0, &pageCount), parser_ok);
    EXPECT_STREQ(key, "Gas Limit ");
    EXPECT_STREQ(value, "10000000000");

    ASSERT_EQ(parser_getItem(&context, 5, key, sizeof(key), value, sizeof(value), 0, &pageCount), parser_ok);
    EXPECT_STREQ(key, "Max Fees ");
    EXPECT_STREQ(value, "FIL 1000.000000000000000000");
}

TEST(FeeDisplay, MaxFeeMultipliesFeeCapByGasLimit) {
    bigint_t fee{};

    // 0x0f4240 = 1,000,000 x 3 = 3,000,000 = 0x2dc6c0
    const auto feeCap = bigint({0x0f, 0x42, 0x40});
    ASSERT_EQ(maxFee(&feeCap, 3, &fee), parser_ok);
    ASSERT_EQ(fee.len, 4u);
    EXPECT_EQ(fee.buffer[0], 0x00);
    EXPECT_EQ(fee.buffer[1], 0x2d);
    EXPECT_EQ(fee.buffer[2], 0xc6);
    EXPECT_EQ(fee.buffer[3], 0xc0);

    // 0xff x INT64_MAX carries into a ninth byte.
    const auto oneByte = bigint({0xff});
    ASSERT_EQ(maxFee(&oneByte, INT64_MAX, &fee), parser_ok);
    const std::vector<uint8_t> expected = {0x00, 0x7f, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x01};
    ASSERT_EQ(fee.len, expected.size());
    EXPECT_EQ(std::vector<uint8_t>(fee.buffer, fee.buffer + fee.len), expected);
}

TEST(FeeDisplay, MaxFeeOfZeroIsZero) {
    bigint_t fee{};
    const auto empty = bigint({});
    ASSERT_EQ(maxFee(&empty, 1000, &fee), parser_ok);
    EXPECT_EQ(fee.len, 0u);

    const auto feeCap = bigint({0x01});
    ASSERT_EQ(maxFee(&feeCap, 0, &fee), parser_ok);
    EXPECT_EQ(fee.len, 0u);
}

TEST(FeeDisplay, MaxFeeRefusesNegativeGasLimit) {
    bigint_t fee{};
    const auto feeCap = bigint({0x01});
    EXPECT_EQ(maxFee(&feeCap, -1, &fee), parser_unexpected_value);
}

TEST(FeeDisplay, MaxFeeTooLargeToShowIsRefused) {
    bigint_t fee{};
    const auto feeCap = bigint(std::vector<uint8_t>(63, 0xff));
    EXPECT_EQ(maxFee(&feeCap, INT64_MAX, &fee), parser_value_out_of_range);
}
