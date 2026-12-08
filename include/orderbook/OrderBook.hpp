#pragma once
#include <cstdint>
#include <optional>
#include <vector>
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

struct OrderLocation
{
    Side side;
    std::uint32_t level;
    Slot slot;
};

class OrderBook {
public:

    explicit OrderBook(Price minPrice, Price maxPrice, std::size_t expectedOrders = 0);

    AddResult AddLimit(Side side, Price price, Quantity qty);
    AddResult AddMarket(Side side, Quantity qty);
    bool Cancel(OrderId id);

    std::optional<Price> BestBid() const;
    std::optional<Price> BestAsk() const;
    Quantity VolumeAt(Side side, Price price) const;
    const Order* GetOrder(OrderId id) const;

private:

    void Match(Order& incoming, std::vector<Level>& opposite, std::vector<Trade>& trades);
    void MatchIncoming(Order& incoming, std::vector<Trade>& trades);

    Slot Allocate(const Order& order);
    void Free(Slot s);
    void PushBack(Level& level, Slot s);
    void Unlink(Level& level, Slot s);

    void UpdateBestBid();
    void UpdateBestAsk();

private:

    OrderId m_nextId = 1;
    std::vector<Level> m_bids;
    std::vector<Level> m_asks;

    std::size_t m_bestBidIndex = 0;
    std::size_t m_bestAskIndex = 0;

    Price m_minPrice;
    Price m_maxPrice;

    std::size_t m_restingBids = 0;
    std::size_t m_restingAsks = 0;
    
    Slot m_freeHead = NIL;
    std::vector<OrderNode> m_orders;
    std::unordered_map<OrderId, OrderLocation> m_orderIndex;
    
};