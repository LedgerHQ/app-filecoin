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

// The Nano review fetches each item through a signed 8-bit index, so a review
// with more than 127 items jumps to Approve at item 128 and signs the rest
// unseen. A message that would need more than 127 items must be refused.

#include <app_mode.h>
#include <gtest/gtest.h>
#include <parser.h>

#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;

Bytes arrayParams(uint8_t count) {
    Bytes params;
    if (count < 24) {
        params.push_back(static_cast<uint8_t>(0x80 + count));
    } else {
        params.push_back(0x98);
        params.push_back(count);
    }
    for (uint8_t i = 0; i < count; i++) params.push_back(0x00);  // integer 0
    return params;
}

// The app calls parser_parse then parser_validate; the item-count cap is
// enforced in parser_validate. Return the validate result for a message whose
// params array has the given element count.
parser_error_t validateWithParamCount(uint8_t count) {
    app_mode_reset();
    static const Bytes prefix = {0x8a, 0x00, 0x42, 0x00, 0x00, 0x43, 0x00, 0x96, 0x01, 0x01, 0x44, 0x00, 0x01,
                                 0x86, 0xa0, 0x19, 0x61, 0xa8, 0x42, 0x00, 0x00, 0x43, 0x00, 0x09, 0xc4, 0x00};
    Bytes message = prefix;
    const Bytes params = arrayParams(count);
    message.push_back(0x58);
    message.push_back(static_cast<uint8_t>(params.size()));
    message.insert(message.end(), params.begin(), params.end());

    parser_context_t ctx{};
    ctx.tx_type = fil_tx;
    const parser_error_t parseErr = parser_parse(&ctx, message.data(), message.size());
    if (parseErr != parser_ok) return parseErr;
    return parser_validate(&ctx);
}

}  // namespace

// 7 base items + 120 params = 127 items: still within reach of the Nano index.
TEST(ReviewItemCap, UpTo127ItemsIsAccepted) { EXPECT_EQ(validateWithParamCount(120), parser_ok); }

// 7 base items + 121 params = 128 items: the first that cannot all be shown.
TEST(ReviewItemCap, Above127ItemsIsRefused) { EXPECT_NE(validateWithParamCount(121), parser_ok); }

TEST(ReviewItemCap, ManyItemsIsRefused) { EXPECT_NE(validateWithParamCount(200), parser_ok); }
