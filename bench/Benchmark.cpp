#include "orderbook/OrderBook.hpp"
#include <random>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <algorithm>
#include <iostream>
#include <utility>
#include <vector>

using Clock = std::chrono::steady_clock;
using std::chrono::duration_cast;
using std::chrono::nanoseconds;

enum class OpType { Limit, Cancel, Market };

struct Operation
{
    OpType operation;
    Side side;
    Price price;
    Quantity qty;
    OrderId id;
};

std::vector<Operation> GenerateOps(std::uint32_t seed, int count)
{
    std::mt19937 gen(seed);

    std::uniform_int_distribution<int> actionDist(0, 99);
    std::normal_distribution<double> priceDist(10000.0, 20.0);
    std::uniform_int_distribution<int> quantityDist(1, 100);
    std::bernoulli_distribution sideDist;

    std::vector<OrderId> limitIds;
    OrderId currId = 1;

    std::vector<Operation> operations;
    operations.reserve(count);

    for (int i = 0; i < count; i++)
    {
        int actionNumber = actionDist(gen);

        if (actionNumber < 60) // limit order
        {
            Price price = std::llround(priceDist(gen));

            Operation op {};
            op.operation = OpType::Limit;
            op.price = price;
            op.side = (sideDist(gen) == true) ? Side::Buy : Side::Sell;
            op.qty = quantityDist(gen);
            op.id = currId++;

            limitIds.push_back(op.id);
            operations.push_back(op);
        }
        else if (actionNumber < 90) // cancel
        {
            if (limitIds.empty())
                continue;

            Operation op {};
            op.operation = OpType::Cancel;

            std::uniform_int_distribution<std::size_t> randomIndex(0, limitIds.size() - 1);
            op.id = limitIds[randomIndex(gen)];

            operations.push_back(op);
        }
        else if(actionNumber < 100) // market order
        {
            Operation op {};
            op.operation = OpType::Market;
            op.side = (sideDist(gen) == true) ? Side::Buy : Side::Sell;
            op.qty = quantityDist(gen);
            op.id = currId++;
            operations.push_back(op);
        }
    }

    return operations;
}

std::size_t RunOp(OrderBook& book, const Operation& op)
{
    std::size_t work = 0;
    switch (op.operation)
    {
        case OpType::Limit: work += book.AddLimit(op.side, op.price, op.qty).trades.size(); break;
        case OpType::Cancel: if (book.Cancel(op.id)) work++; break;
        case OpType::Market: work += book.AddMarket(op.side, op.qty).trades.size(); break;
    }
    return work;
}

std::size_t RunOps(OrderBook& book, const std::vector<Operation>& ops)
{
    std::size_t work = 0;
    for (const Operation& op : ops)
        work += RunOp(book, op);
    return work;
}

int main()
{
    auto ops = GenerateOps(1, 1'000'000);

    std::size_t expectedWork = 0;
    {
        OrderBook warmup(5000, 30000, ops.size());
        expectedWork = RunOps(warmup, ops);
    }

    std::vector<double> durations;
    
    for (int i = 0; i < 5; i++)
    {
        OrderBook book(5000, 30000, ops.size());

        const auto start = Clock::now();
        const std::size_t work = RunOps(book, ops);
        const auto end = Clock::now();

        const double seconds = std::chrono::duration<double>(end - start).count();
        durations.push_back(seconds);

        if (expectedWork != work)
        {
            std::cerr << "Work is inconsistent between runs!" << std::endl;
            return 1;
        }
    }

    {
        OrderBook book(5000, 30000, ops.size());
        std::vector<std::int64_t> latencies;
        latencies.reserve(ops.size());

        std::int64_t largestLatency = -1;
        std::size_t largestLatencyOrderIndex = 0;

        for (std::size_t i = 0; i < ops.size(); i++)
        {
            const auto& op = ops[i];
            const auto latencyStart = Clock::now();
            RunOp(book, op);
            const auto latencyEnd = Clock::now();

            const std::int64_t latency = duration_cast<nanoseconds>(latencyEnd - latencyStart).count();
            latencies.push_back(latency);
            
            if (latency > largestLatency)
            {
                largestLatency = latency;
                largestLatencyOrderIndex = i;
            }
        }

        std::cout << "Largest Latency Order Index: " << largestLatencyOrderIndex << std::endl;
        std::cout << "Largest Latency Order Type: " << std::underlying_type_t<OpType>(ops[largestLatencyOrderIndex].operation) << std::endl;

        std::sort(latencies.begin(), latencies.end());

        auto p50 = latencies[static_cast<std::size_t>(0.50 * (latencies.size() - 1))];
        auto p90 = latencies[static_cast<std::size_t>(0.90 * (latencies.size() - 1))];
        auto p99 = latencies[static_cast<std::size_t>(0.99 * (latencies.size() - 1))];
        auto p999 = latencies[static_cast<std::size_t>(0.999 * (latencies.size() - 1))];
        auto pMax = latencies.back();

        std::cout << "p50: " << p50 << std::endl;
        std::cout << "p90: " << p90 << std::endl;
        std::cout << "p99: " << p99 << std::endl;
        std::cout << "p99.9: " << p999 << std::endl;
        std::cout << "pMax: " << pMax << std::endl;
    }

    std::sort(durations.begin(), durations.end());
    double median = durations[2];

    std::cout << "Median: " << median << std::endl;
    std::cout << std::fixed << std::setprecision(0) <<"Ops/sec: " << ops.size() / median << std::endl;

    std::cout << "All durations: ";
    for (double s : durations)
        std::cout << std::fixed << std::setprecision(4) << s << " ";
    std::cout << std::endl;
}