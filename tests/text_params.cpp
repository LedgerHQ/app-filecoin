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

// A valid ten-field Filecoin message (protocol-0 addresses, method 2) whose
// params are the supplied CBOR item, wrapped in a byte string.
std::vector<uint8_t> messageWithParams(const std::vector<uint8_t> &params) {
    static constexpr std::array<uint8_t, 26> prefix = {
        0x8a, 0x00, 0x42, 0x00, 0x00, 0x43, 0x00, 0x96, 0x01, 0x01, 0x44, 0x00, 0x01,
        0x86, 0xa0, 0x19, 0x61, 0xa8, 0x42, 0x00, 0x00, 0x43, 0x00, 0x09, 0xc4, 0x02,
    };
    std::vector<uint8_t> message(prefix.begin(), prefix.end());
    message.push_back(0x58);
    message.push_back(static_cast<uint8_t>(params.size()));
    message.insert(message.end(), params.begin(), params.end());
    return message;
}

std::vector<uint8_t> textItem(const std::string &text) {
    std::vector<uint8_t> item = {static_cast<uint8_t>(0x60 + text.size())};
    item.insert(item.end(), text.begin(), text.end());
    return item;
}

// Value shown for params item `paramIdx` (0-based) of a normal-mode review.
std::string paramValue(const std::vector<uint8_t> &params, uint8_t paramIdx) {
    app_mode_reset();
    static std::vector<uint8_t> message;
    message = messageWithParams(params);
    parser_context_t context{};
    context.tx_type = fil_tx;
    EXPECT_EQ(parser_parse(&context, message.data(), message.size()), parser_ok);
    EXPECT_EQ(parser_validate(&context), parser_ok);

    uint8_t numItems = 0;
    EXPECT_EQ(parser_getNumItems(&context, &numItems), parser_ok);
    const uint8_t numParams = params[0] - 0x80;

    char key[40] = {};
    char value[200] = {};
    uint8_t pageCount = 0;
    EXPECT_EQ(parser_getItem(&context, numItems - numParams + paramIdx, key, sizeof(key), value, sizeof(value), 0,
                             &pageCount),
              parser_ok);
    EXPECT_GE(pageCount, 1);
    return value;
}

std::vector<uint8_t> threeParams(const std::vector<uint8_t> &middle) {
    std::vector<uint8_t> params = {0x83, 0x01};
    params.insert(params.end(), middle.begin(), middle.end());
    params.push_back(0x02);
    return params;
}

}  // namespace

TEST(TextParams, PrintableTextIsShownAsText) {
    EXPECT_EQ(paramValue(threeParams(textItem("hello world")), 1), "hello world");
}

// A leading NUL used to give the item zero pages, and the Nano review skipped
// it: Params |2| never appeared although its bytes were signed.
TEST(TextParams, LeadingNulIsShownAsHex) {
    const std::string text("\0attacker", 9);
    EXPECT_EQ(paramValue(threeParams(textItem(text)), 1), "0061747461636b6572");
}

// "1\0999999" used to render as "1", the same screen as the param "1".
TEST(TextParams, EmbeddedNulIsShownAsHex) {
    const std::string text(
        "1\0"
        "999999",
        8);
    EXPECT_EQ(paramValue(threeParams(textItem(text)), 1), "3100393939393939");
}

TEST(TextParams, ControlCharactersAreShownAsHex) {
    EXPECT_EQ(paramValue(threeParams(textItem("a\nb\x7f")), 1), "610a627f");
}
