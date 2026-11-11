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

// A CID is a byte string wrapped in CBOR tag 42, and tinycbor does not count a
// tag as an element. Walking the params array with one advance per element
// therefore stopped on the tag's content after a tagged element, repeating that
// element and dropping the last one, which was still signed. The Init.Exec
// params of a multisig-create are exactly this shape ([CodeCID, Constructor
// Params]), so the signers and threshold were never shown.

#include <app_mode.h>
#include <gtest/gtest.h>
#include <parser.h>

#include <cstring>
#include <string>
#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;

Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const auto &p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}

// Wrap bytes in a CBOR byte string header (small lengths only, enough here).
Bytes bstr(const Bytes &b) {
    Bytes out;
    if (b.size() < 24) {
        out.push_back(static_cast<uint8_t>(0x40 + b.size()));
    } else {
        out.push_back(0x58);
        out.push_back(static_cast<uint8_t>(b.size()));
    }
    out.insert(out.end(), b.begin(), b.end());
    return out;
}

// A valid dag-cbor CID: tag 42 wrapping a byte string that starts with the
// multibase prefix 0x00 and the dag-cbor codec 0x71.
Bytes cidTag() {
    return cat({{0xd8, 0x2a}, bstr(cat({{0x00, 0x01, 0x71, 0xa0, 0xe4, 0x02, 0x20}, Bytes(32, 0xAA)}))});
}

// Ten-field Filecoin message, protocol-0 addresses, params field replaced.
Bytes filecoinMessageWithParams(const Bytes &params) {
    static const Bytes prefix = {0x8a, 0x00, 0x42, 0x00, 0x00, 0x43, 0x00, 0x96, 0x01, 0x01, 0x44, 0x00, 0x01,
                                 0x86, 0xa0, 0x19, 0x61, 0xa8, 0x42, 0x00, 0x00, 0x43, 0x00, 0x09, 0xc4, 0x00};
    Bytes message = prefix;
    if (params.size() < 24) {
        message.push_back(static_cast<uint8_t>(0x40 + params.size()));
    } else {
        message.push_back(0x58);
        message.push_back(static_cast<uint8_t>(params.size()));
    }
    message.insert(message.end(), params.begin(), params.end());
    return message;
}

struct Review {
    parser_error_t parseErr;
    std::vector<std::pair<std::string, std::string>> params;  // only the "Params |k|" items
};

Review review(const Bytes &params) {
    app_mode_reset();
    const Bytes message = filecoinMessageWithParams(params);
    parser_context_t ctx{};
    ctx.tx_type = fil_tx;
    Review r{};
    r.parseErr = parser_parse(&ctx, message.data(), message.size());
    if (r.parseErr != parser_ok) return r;

    uint8_t itemCount = 0;
    if (parser_getNumItems(&ctx, &itemCount) != parser_ok) {
        r.parseErr = parser_unexpected_error;
        return r;
    }
    for (uint8_t i = 0; i < itemCount; i++) {
        char key[40] = {};
        char value[100] = {};
        uint8_t pageCount = 0;
        const parser_error_t e = parser_getItem(&ctx, i, key, sizeof(key), value, sizeof(value), 0, &pageCount);
        if (e != parser_ok) {
            r.parseErr = e;
            return r;
        }
        if (std::string(key).rfind("Params |", 0) == 0) {
            r.params.emplace_back(key, value);
        }
    }
    return r;
}

}  // namespace

// [CID, 5, 6]: before the fix this showed the CID, the CID again, then 5, and
// never 6. After the fix each element appears once, in order.
TEST(TaggedParams, ArrayAfterCidIsShownInOrder) {
    const Review r = review(cat({{0x83}, cidTag(), {0x05, 0x06}}));
    ASSERT_EQ(r.parseErr, parser_ok);
    ASSERT_EQ(r.params.size(), 3u);
    EXPECT_EQ(r.params[0].first, "Params |1| ");
    EXPECT_EQ(r.params[1].first, "Params |2| ");
    EXPECT_EQ(r.params[2].first, "Params |3| ");
    EXPECT_NE(r.params[0].second, r.params[1].second);  // the CID is not repeated
    EXPECT_EQ(r.params[1].second, "5");
    EXPECT_EQ(r.params[2].second, "6");
}

// A map {1: CID, 2: 99}: the value after the CID (99) used to be hidden.
TEST(TaggedParams, MapValueAfterCidIsShown) {
    const Review r = review(cat({{0xa2, 0x01}, cidTag(), {0x02, 0x18, 0x63}}));
    ASSERT_EQ(r.parseErr, parser_ok);
    ASSERT_EQ(r.params.size(), 4u);
    EXPECT_EQ(r.params[0].second, "1");
    EXPECT_EQ(r.params[2].second, "2");
    EXPECT_EQ(r.params[3].second, "99");
}

// A tagged element at the end is shown and no trailing element is dropped.
TEST(TaggedParams, TrailingElementAfterCidIsNotDropped) {
    const Review with = review(cat({{0x83}, cidTag(), {0x05, 0x06}}));
    const Review wo = review(cat({{0x83}, cidTag(), {0x05, 0x18, 0xff}}));  // last element 255, not 6
    ASSERT_EQ(with.parseErr, parser_ok);
    ASSERT_EQ(wo.parseErr, parser_ok);
    ASSERT_EQ(with.params.size(), 3u);
    ASSERT_EQ(wo.params.size(), 3u);
    EXPECT_NE(with.params[2].second, wo.params[2].second);  // the last element reaches a screen
}

// A tag other than 42 inside params is refused rather than silently shifting
// the walk.
TEST(TaggedParams, NonCidTagIsRejected) {
    const Review r = review(cat({{0x83}, {0xc1}, bstr(Bytes(4, 0x00)), {0x05, 0x06}}));  // tag 1
    EXPECT_NE(r.parseErr, parser_ok);
}

// Nested tags would hide one element per extra tag; they are refused.
TEST(TaggedParams, NestedTagsAreRejected) {
    const Review r = review(Bytes{0x84, 0xc1, 0xc2, 0xc3, 0x41, 0x00, 0x18, 0x64, 0x18, 0x65, 0x18, 0x66});
    EXPECT_NE(r.parseErr, parser_ok);
}
