/*
 * SPDX-FileCopyrightText: 2017-2017 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */
#ifndef _FCITX_LIBIME_PINYIN_PINYINDATA_P_H_
#define _FCITX_LIBIME_PINYIN_PINYINDATA_P_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "libime/core/utils_p.h"

namespace libime {

using InnerSegmentMap =
    std::unordered_map<std::string,
                       std::vector<std::pair<std::string, std::string>>,
                       StringHash, std::equal_to<>>;

const std::unordered_map<std::string,
                         std::vector<std::pair<std::string, std::string>>,
                         StringHash, std::equal_to<>> &
getInnerSegmentV2();

constexpr std::array<bool, 1500> validInitialFinal = []() constexpr {
    constexpr std::array valid = {
        560,  1067, 561,  569,  521,  581,  584,  1430, 586,  588,  435,  764,
        455,  447,  452,  457,  438,  465,  1465, 466,  159,  373,  126,  626,
        874,  129,  137,  142,  140,  139,  143,  507,  145,  339,  141,  134,
        498,  128,  375,  147,  1182, 132,  376,  378,  379,  760,  1460, 1201,
        1265, 392,  131,  391,  386,  19,   400,  390,  389,  385,  401,  403,
        374,  62,   63,   66,   64,   1479, 393,  388,  70,   446,  565,  75,
        404,  80,   1436, 1120, 439,  436,  621,  1015, 78,   328,  1252, 77,
        960,  587,  81,   83,   85,   895,  835,  757,  1387, 759,  763,  766,
        1434, 767,  1466, 772,  450,  127,  1253, 520,  773,  1057, 628,  372,
        1116, 1306, 259,  1143, 777,  1059, 1061, 1062, 1066, 442,  1077, 1082,
        1467, 1058, 459,  562,  189,  645,  941,  649,  1081, 1251, 894,  1366,
        827,  1083, 1079, 1240, 444,  1242, 125,  1244, 21,   136,  823,  453,
        643,  898,  758,  893,  1144, 765,  267,  1243, 1307, 1005, 1321, 407,
        266,  311,  65,   992,  839,  264,  701,  1123, 192,  1056, 829,  1313,
        1374, 996,  828,  820,  1119, 72,   337,  1325, 1330, 935,  1432, 582,
        822,  559,  1335, 263,  1438, 454,  1145, 1304, 999,  1305, 387,  326,
        1122, 1367, 397,  1004, 434,  897,  1129, 1139, 1128, 1020, 437,  316,
        1372, 868,  273,  1241, 879,  312,  0,    1141, 997,  1431, 1365, 377,
        896,  993,  1302, 704,  68,   566,  1315, 1248, 1364, 583,  1127, 252,
        451,  881,  74,   1482, 130,  265,  440,  892,  891,  314,  875,  880,
        1470, 463,  445,  310,  333,  871,  1331, 1323, 1118, 869,  870,  20,
        124,  585,  1314, 873,  1065, 384,  994,  1268, 501,  1267, 1481, 1117,
        335,  1312, 69,   18,   198,  570,  821,  1181, 931,  186,  695,  824,
        1018, 325,  1178, 761,  1022, 834,  277,  1371, 1370, 620,  448,  1078,
        1017, 462,  338,  1000, 1016, 825,  331,  321,  383,  254,  563,  395,
        1019, 872,  323,  380,  953,  322,  1179, 819,  959,  315,  526,  318,
        261,  696,  313,  1263, 564,  1269, 504,  1121, 1469, 876,  496,  449,
        1473, 826,  762,  1021, 1375, 1124, 523,  622,  998,  1089, 1183, 271,
        995,  1247, 1245, 558,  1477, 711,  648,  715,  710,  942,  705,  1475,
        699,  503,  703,  697,  698,  702,  269,  700,  15,   624,  647,  1429,
        627,  650,  646,  16,   644,  632,  631,  625,  623,  525,  248,  524,
        522,  519,  508,  502,  500,  499,  497,  1207, 209,  196,  1486, 2,
        202,  194,  193,  188,  1435, 6,    1433, 275,  276,  260,  262,  256,
        250,  255,  253,  8,    251,  249,  1203, 1205, 1186, 1206, 1190, 1480,
        1189, 1191, 955,  957,  958,  956,  10,   954,  1468, 943,  938,  937,
        934,  933,  932,  930,  1185, 1180, 23,   11,   13,   7,    4,    3,
        1,    1428, 1427, 1426, 1462, 1463, 1464, 1471, 1472, 1474, 1476, 1478,
        1483, 1484, 1485, 1487,
    };

    std::array<bool, 1500> result{};
    for (auto i : valid) {
        result[i] = true;
    }
    return result;
}();

inline constexpr uint16_t invalidInitialFinalId = 0xFFFF;

// Compact compile-time ID in [0, validInitialFinalCount) for each valid
// (initial, final) pair, or invalidInitialFinalId if invalid.
inline constexpr std::pair<std::array<uint16_t, validInitialFinal.size()>,
                           uint16_t>
    validInitialFinalIdTable = []() constexpr {
        std::array<uint16_t, validInitialFinal.size()> table{};
        table.fill(invalidInitialFinalId);
        uint16_t nextId = 0;
        for (size_t i = 0; i < validInitialFinal.size(); ++i) {
            if (validInitialFinal[i]) {
                table[i] = nextId++;
            }
        }
        return std::pair{table, nextId};
    }();

inline constexpr uint16_t validInitialFinalCount =
    validInitialFinalIdTable.second;

} // namespace libime

#endif // _FCITX_LIBIME_PINYIN_PINYINDATA_P_H_
