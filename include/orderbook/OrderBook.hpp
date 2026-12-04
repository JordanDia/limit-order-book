#pragma once
#include <cstdint>
#include <optional>
#include <map>
#include <vector>
#include <functional>
#include <unordered_map>
#include <limits>

using OrderId   = std::uint64_t;
using Price     = std::int64_t;
using Quantity  = std::uint32_t;

using Slot      = std::uint32_t;
constexpr Slot NIL = std::numeric_limits<Slot>::max();

enum class Side { Buy, Sell };

struct Trade
{
    OrderId buyId;
    OrderId sellId;
    Price price;
    Quantity quantity;

    bool operator==(const Trade&) const = default;
};

struct AddResult
{
    std::optional<OrderId> id;
    std::vector<Trade> trades;

    bool operator==(const AddResult&) const = default;
};

struct Order
{
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;
};

struct OrderNode
{
    Order order;
    Slot prev = NIL;
    Slot next = NIL;
};

struct Level
{
    Slot head = NIL;
    Slot tail = NIL;
};

using BidMap = std::map<Price, Level, std::greater<Price>>;
using AskMap = std::map<Price, Level>;

struct OrderLocation
{
    Side side;
    BidMap::iterator bidLevel;
    AskMap::iterator askLevel;
    Slot slot;
};

class OrderBook {
public:

    explicit OrderBook(std::size_t expectedOrders = 0);

    AddResult AddLimit(Side side, Price price, Quantity qty);
    AddResult AddMarket(Side side, Quantity qty);
    bool Cancel(OrderId id);

    std::optional<Price> BestBid() const;
    std::optional<Price> BestAsk() const;
    Quantity VolumeAt(Side side, Price price) const;
    const Order* GetOrder(OrderId id) const;

private:

    template<typename OppositeBook>
    void Match(Order& incoming, OppositeBook& opposite, std::vector<Trade>& trades);
    void MatchIncoming(Order& incoming, std::vector<Trade>& trades);

    Slot Allocate(const Order& order);
    void Free(Slot s);
    void PushBack(Level& level, Slot s);
    void Unlink(Level& level, Slot s);

private:

    OrderId m_nextId = 1;
    BidMap m_bids;
    AskMap m_asks;
    
    Slot m_freeHead = NIL;
    std::vector<OrderNode> m_orders;
    std::unordered_map<OrderId, OrderLocation> m_orderIndex;
    
};