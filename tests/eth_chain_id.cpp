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
#include <hexutils.h>
#include <parser.h>
#include <parser_evm.h>

#include <cstring>
#include <vector>

namespace {

parser_error_t parseEth(const char *hex) {
    app_mode_reset();
    static std::vector<uint8_t> message;
    message.resize(strlen(hex) / 2);
    message.resize(parseHexString(message.data(), static_cast<uint16_t>(message.size()), hex));
    parser_context_t context{};
    context.tx_type = eth_tx;
    return parser_parse_eth(&context, message.data(), message.size());
}

}  // namespace

// An ERC-20 transfer (axlUSDC) with the chain ID 314 that Filecoin wallets send.
TEST(EthChainId, TransferForFilecoinIsAccepted) {
    EXPECT_EQ(
        parseEth("f86c0c8506fc23ac00830186a094eb466342c4d449bc9f53a865d5cb90586f40521580b844a9059cbb00000000000000"
                 "00000000004e83362442b8d1bec281594cea3050c8eb01311c0000000000000000000000000000000000000000000000"
                 "000000000005f5e10082013a8080"),
        parser_ok);
}

// The same transfer without EIP-155 fields is valid on every EVM chain that
// accepts unprotected transactions, Ethereum mainnet included. It showed the
// same screens as the chain-314 one.
TEST(EthChainId, TransferWithoutChainIdIsRefused) {
    EXPECT_EQ(
        parseEth("f8670c8506fc23ac00830186a094eb466342c4d449bc9f53a865d5cb90586f40521580b844a9059cbb00000000000000"
                 "00000000004e83362442b8d1bec281594cea3050c8eb01311c0000000000000000000000000000000000000000000000"
                 "000000000005f5e100"),
        parser_invalid_chain_id);
    EXPECT_EQ(parseEth("e9078504a817c800825208944e83362442b8d1bec281594cea3050c8eb01311c880de0b6b3a764000080"),
              parser_invalid_chain_id);
}
