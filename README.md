# Limit Order Book

[![CI](https://github.com/JordanDia/limit-order-book/actions/workflows/ci.yaml/badge.svg)](https://github.com/JordanDia/limit-order-book/actions/workflows/ci.yaml)

A limit order book and matching engine in C++20, tested with GoogleTest.

An exchange keeps one order book per stock: every buy order (bid) and sell order (ask) that hasn't traded yet, sorted by price. When a new order comes in, the matching engine checks whether it crosses the other side of the book. If it does, trades happen; if anything is left over, a limit order rests in the book and waits.

Matching follows **price-time priority**: the best price trades first, and among orders at the same price, the one that arrived first trades first.

## Features

- **Limit orders**: trade against the opposite side while the price crosses, then rest the remainder.
- **Market orders**: trade against the opposite side with no price limit. Anything left once that side is empty is discarded, never rested.
- **Cancel** a resting order by id.
- **Queries**: best bid, best ask, total volume at a price, and lookup of a resting order by id.
- **Validation**: a quantity of 0, or a limit price outside the book's price band, is rejected without using up an id.
- Trades always execute at the **resting** order's price.

Prices are integers in ticks (`15000` means $150.00), which avoids floating-point rounding.

## API

```cpp
explicit OrderBook(Price minPrice, Price maxPrice, std::size_t expectedOrders = 0);

AddResult AddLimit(Side side, Price price, Quantity qty);
AddResult AddMarket(Side side, Quantity qty);
bool Cancel(OrderId id);

std::optional<Price> BestBid() const;
std::optional<Price> BestAsk() const;
Quantity VolumeAt(Side side, Price price) const;
const Order* GetOrder(OrderId id) const;
```

`AddResult` holds the new order's id (`std::nullopt` if it was rejected) and the list of trades it caused.

`minPrice` and `maxPrice` set the price band the book covers, both ends included. The book allocates one level per tick in the band for each side up front, and a limit order priced outside the band is rejected. The constructor throws `std::invalid_argument` unless `minPrice` is below `maxPrice`. The tests and the benchmark use a band of 5,000 to 30,000 ticks ($50.00 to $300.00).

`expectedOrders` reserves space in both the order pool and the order index. The pointer returned by `GetOrder` points into the pool, so it is only valid until the next call that changes the book: adding an order can grow the pool and move it, and a filled or cancelled order's slot is reused.

## Design

```cpp
std::vector<OrderNode>                      m_orders;      // pool: every order lives here
Slot                                        m_freeHead;    // first unused slot in the pool
std::vector<Level>                          m_bids;        // one level per price in the band
std::vector<Level>                          m_asks;        // index = price - m_minPrice
std::size_t                                 m_bestBidIndex;
std::size_t                                 m_bestAskIndex;
std::size_t                                 m_restingBids; // orders resting on each side
std::size_t                                 m_restingAsks;
std::unordered_map<OrderId, OrderLocation>  m_orderIndex;

struct OrderNode { Order order; Slot prev, next; };  // Slot = uint32_t index into m_orders
struct Level     { Slot head, tail; };               // oldest and newest order at a price
```

- **All orders live in one preallocated pool**, a `std::vector<OrderNode>`. A slot is a 32-bit index into it, and `NIL` (the largest `uint32_t`) means "no slot". Adding an order takes a slot and never allocates once the pool is warm.
- **Each price level is a doubly linked list through the pool**, linked by `prev`/`next` indices. `Level` holds only the head (oldest order, which matches first) and the tail (newest, where new orders join), so price-time priority is the order of the links. Indices are used instead of pointers because they stay valid when the vector grows and are half the size.
- **Freed slots form an intrusive free list.** A removed order's slot is pushed onto a singly linked list that reuses the slot's own `next` field, starting at `m_freeHead`. The next new order pops it. Both are O(1), and the list needs no memory of its own. Levels need `prev` because Cancel removes from the middle; the free list is only ever pushed and popped at the front, so it doesn't.
- **One flat array of levels per side, indexed by price.** The level for a price is at `price - m_minPrice`, so finding it is a subtraction and one array access, with no tree to walk and nothing to allocate. Every level in the band exists from the start; a level with `head == NIL` has no orders. With a band of 5,000 to 30,000 ticks that is 25,001 levels of 8 bytes each, about 200 KB per side.
- **The best bid and best ask are tracked as indices.** Adding an order at a better price updates the index directly. When the best level empties, through a fill or a cancel, the book scans to the next level that has orders: downwards for bids, upwards for asks. The book also counts the orders resting on each side. When a side's count reaches zero there is nothing to find, so the scan is skipped, and `BestBid`/`BestAsk` report that side as empty.
- **An index from order id to its location** (side, the index of its price level, and the order's slot). Neither a level's index nor a resting order's slot ever changes, so Cancel can unlink the order without searching.
- **One matching loop.** `Match` takes the opposite side's levels, so the same code serves buys (walking the asks) and sells (walking the bids). A market order reuses it with a price that always crosses: `numeric_limits<Price>::max()` for a buy, `min()` for a sell. Trades use the resting order's price, so that sentinel never appears in a trade.

## Cost of each operation

F is the number of fills an incoming order makes, N the number of orders resting at one price, and S the number of empty levels the book steps over to reach the next level with orders.

| Operation | Cost | Why |
|---|---|---|
| `AddLimit` that rests without trading | O(1) | The level is found by index; linking the order onto the level and the index insert are O(1) |
| `AddLimit` / `AddMarket` that trades | O(F + S) | Each fill is O(1) at the front of the best level; each time a level empties, the book scans to the next one with orders |
| `Cancel` | O(1), or O(S) if it empties the best level | The index stores the order's slot and its level's index, so the order is unlinked without any search; emptying the best level triggers the scan |
| `BestBid` / `BestAsk` | O(1) | The tracked best index |
| `VolumeAt` | O(N) | The level is found by index, then its orders are summed |
| `GetOrder` | O(1) average | Hash lookup in the index |

S is the trade-off against a tree. In a dense book the next level is one or two ticks away, so the scan is a few array reads. In a sparse book it is longer: with two orders at opposite ends of a 25,001-level band, removing one scans almost the whole band to reach the other. When a side loses its last order there is no scan, because the resting-order count is zero. A `std::map` costs O(log P) every time, where P is the number of price levels on the side, but never scans.

## Build and test

Requires CMake 3.20+ and a C++20 compiler. GoogleTest is downloaded automatically by CMake.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The test suite covers resting orders, matching across levels, FIFO within a level, partial fills, cancels, market orders, validation, the edges of the price band, and a full multi-step scenario (`FullWorkedExample`) that checks every trade and the book after each step. A randomized test also runs 20 seeds of 4,000 random operations each against a simple reference implementation (`tests/ReferenceBook`) and checks that the two books agree after every step.

GitHub Actions builds the project and runs the tests on every push with both GCC and Clang, and runs them again in a Clang Debug build with AddressSanitizer and UndefinedBehaviorSanitizer, which catch memory errors and undefined behaviour.

## Benchmark

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target orderbook_bench
./build-release/orderbook_bench
```

The benchmark generates 1,000,000 operations from a fixed seed: 60% limit orders, 30% cancels of a random earlier limit order, and 10% market orders. Limit prices follow a normal distribution around 10,000 ticks (standard deviation 20) and quantities are uniform from 1 to 100. Buys and sells share one mid price, so many limit orders cross and trade straight away.

Every book is constructed with `OrderBook(5000, 30000, ops.size())`, which sets the price band and pre-sizes the order pool and index. After one untimed warm-up run, the benchmark measures:

- **Throughput:** 5 timed runs, each on a fresh book, reporting the median.
- **Latency:** one more run on a fresh book that times every operation on its own and reports percentiles.

| Throughput | Result |
|---|---|
| Operations per second | ~10.2 million |
| Average time per op | ~98 ns |

| Latency per op | Result |
|---|---|
| p50 | 100 ns |
| p90 | 200–300 ns |
| p99 | 500 ns |
| p99.9 | 700 ns |
| max | ~40–89 µs (a different op each run) |

Measured on an Intel Core i9-12900KF, Windows 11, GCC 15.2 (MinGW-w64), `-O3` Release build. Seven runs of the benchmark gave between 10.04M and 10.27M ops/sec, with a median of 10.23M.

Notes on the latency numbers:

- On Windows `steady_clock` ticks every 100 ns, so per-op latencies are rounded to multiples of 100 ns. Each measurement also includes the cost of two `now()` calls. The low percentiles are therefore approximate; p99 and above are less affected.
- The max varies from run to run and lands on a different operation each time, which points to the OS (thread preemption, interrupts, core migration on a hybrid CPU) rather than the book itself.

### Finding: hash table rehashing caused a 1.8 ms tail spike

The first latency run showed a max of about 1.8 ms, roughly 10,000 times the median, and it was on the **same operation (index 901,030) in every run**. A spike at a fixed point is caused by the code, not the OS. That operation was a limit order, which inserts into the `std::unordered_map` order index. When the number of resting orders reaches a new high, the map grows its bucket array and moves every entry into it in one go, which took about 1.8 ms.

`OrderBook` now takes an optional `expectedOrders` argument and reserves the index up front. With it:

| | Before | After |
|---|---|---|
| Max latency | ~1.8 ms, always the same op | ~70–130 µs, a different op each run |
| Throughput | ~6.2M ops/sec | ~7.0M ops/sec |

Throughput improved by more than the one spike accounts for, because the index had also been rehashing at every smaller growth step on the way up.

### Order pool vs `std::list`

The first version stored each price level as a `std::list<Order>`, so every resting order was a separate heap allocation, and walking a level followed pointers to wherever the allocator had put each node. Replacing the lists with the pool described under [Design](#design) gave:

| | `std::list` levels | Order pool |
|---|---|---|
| Throughput | ~7.0M ops/sec | **~8.2M ops/sec** (+17%) |
| Average time per op | ~143 ns | **~122 ns** |
| p50 | 100–200 ns | 100 ns |
| p99 | 600 ns | **500 ns** |
| p99.9 | 800–900 ns | **700–800 ns** |

Same benchmark, seed and machine for both. The average op got about 20 ns faster, but p99 and p99.9 each dropped by about 100 ns, which fits removing allocation: an occasional slow `malloc` shows up at p99 and above, and the pool makes no allocations once it has grown to size. At that point the levels were still stored in a `std::map` and the index in a `std::unordered_map`, both node-based.

### Flat price array vs `std::map`

The levels on each side were then moved from a `std::map` keyed by price to the flat array described under [Design](#design):

| | `std::map` levels | Flat price array |
|---|---|---|
| Throughput | ~8.2M ops/sec | **~10.2M ops/sec** (+25%) |
| Average time per op | ~122 ns | **~98 ns** |
| p50 | 100 ns | 100 ns |
| p90 | 300 ns | 200–300 ns |
| p99 | 500 ns | 500 ns |
| p99.9 | 700–800 ns | 700 ns |

Same benchmark, seed and machine for both. With the map, every order that rested had to walk the tree to find its level, following a pointer at each step, and creating or removing a level allocated or freed a tree node. With the array, the level is found by one subtraction and one array access, and levels are never created or removed. The benchmark's prices sit within a few dozen ticks of 10,000, so the levels it touches are next to each other in memory and the scan for the next level is short. That is the favourable case for a flat array; a book with orders spread thinly over a wide band would scan further.

The order index is still a `std::unordered_map`, which is now the main node-based structure left on the hot path.

## Possible improvements

- Keep a running total per level to make `VolumeAt` O(1).
- Track which levels have orders in a bitmap, so the scan for the next level checks 64 levels per word instead of one at a time.
- Order ids are handed out in sequence, so the `unordered_map` index could be a plain array indexed by id, trading memory for a lookup with no hashing.
- Use a cycle counter (`rdtsc`) for latency, to get below the 100 ns resolution of `steady_clock` on Windows.
- Pin the benchmark thread to one core and raise its priority, to reduce OS noise in the tail.
