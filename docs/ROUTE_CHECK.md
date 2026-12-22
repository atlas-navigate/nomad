# NOMAD's routes against another router

22 December 2026, on a PC. NOMAD's routes come from the finished US card image. [Valhalla](https://github.com/valhalla/valhalla) is a well-known router made by other people. It used the same OpenStreetMap files, one region at a time.

The two know different speeds, so their times differ a little everywhere. To compare fairly, Valhalla also timed NOMAD's own route, by Valhalla's speeds.

| Region | City pairs | Compared | Typical difference in length | Over 10% apart, in length or time |
|---|---|---|---|---|
| Northeast | 200 | 200 | 0.2% | 3 |
| Midwest | 260 | 246 | 0.1% | 4 |
| West | 200 | 197 | under 0.1% | 5 |
| South | 260 | 198 | 0.1% | 2 |
| **All** | **920** | **841** | | **14** |

The other 79 pairs have an end outside the region Valhalla had. NOMAD, with the whole country, found a route for every one of them.

NOMAD's times are typically about 3% longer than Valhalla's.

## Every difference over 10%

| Route | NOMAD | Valhalla | NOMAD's route by Valhalla's speeds | Why |
|---|---|---|---|---|
| Lock Haven to Saratoga Springs | 517 km, 328 min | 465 km, 310 min | 2% slower | Longer way, nearly as fast |
| Melrose to Marlborough | 63 km, 49 min | 57 km, 49 min | same | Longer way, as fast |
| Dover to Troy | 372 km, 232 min | 293 km, 228 min | 1% faster | Longer way, as fast |
| Iowa City to Eau Claire | 494 km, 332 min | 449 km, 301 min | 5% slower | NOMAD expects less speed on the shorter roads |
| Watertown to Saint Paul | 345 km, 254 min | 340 km, 227 min | 2% slower | Nearly the same way; NOMAD expects less speed |
| Evansville to Moline | 674 km, 381 min | 600 km, 361 min | 3% slower | Longer way, nearly as fast |
| Port Huron to Elizabethtown | 743 km, 437 min | 839 km, 477 min | – | NOMAD crosses Kentucky on I-71, which Valhalla's Midwest map does not have. On the parts each map does have, they agree |
| Susanville to Davis | 373 km, 224 min | 319 km, 203 min | 7% slower | NOMAD expects less speed on the shorter roads |
| Barstow to Palm Desert | 221 km, 127 min | 199 km, 129 min | 6% faster | NOMAD takes I-15, I-215 and I-10, Valhalla the desert roads |
| Albany to Nampa | 776 km, 450 min | 684 km, 437 min | same | Longer way, as fast |
| Ogden to Stockton | 1,178 km, 627 min | 1,248 km, 701 min | 13% faster | NOMAD stays on I-80. Valhalla leaves it for a slower detour |
| Vernal to Price | 181 km, 141 min | 181 km, 124 min | same | The same way; NOMAD expects less speed |
| Palm Bay to Lakeland | 171 km, 110 min | 192 km, 111 min | 4% faster | Shorter way, as fast |
| Salem to Blacksburg | 50 km, 39 min | 50 km, 36 min | same | The same way; NOMAD expects less speed |

In the 13 of these that Valhalla could time from start to end, NOMAD's route was at most 7% slower than Valhalla's own. The other 827 routes were not timed this way: there the two were within 10% of each other in both length and time.

To repeat it: `sim/route_pairs.cpp` makes NOMAD's routes, and `sim/compare_routes.py` compares them.
