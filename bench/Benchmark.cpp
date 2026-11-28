#include "orderbook/OrderBook.hpp"
#include <random>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <cassert>
#include <iostream>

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

std::size_t RunOps(OrderBook& book, const std::vector<Operation>& ops)
{
    std::size_t work = 0;
    for (const Operation& op : ops)
    {
        switch (op.operation)
        {
            case OpType::Limit: work += book.AddLimit(op.side, op.price, op.qty).trades.size(); break;
            case OpType::Cancel: if (book.Cancel(op.id)) work++; break;
            case OpType::Market: work += book.AddMarket(op.side, op.qty).trades.size(); break;
        }
    }
    return work;
}


int main()
{
    auto ops = GenerateOps(1, 1'000'000);

    std::size_t expectedWork = 0;
    {
        OrderBook warmup;
        expectedWork = RunOps(warmup, ops);
    }

    std::vector<double> durations;
    for (int i = 0; i < 5; i++)
    {
        OrderBook book;
        const auto start = std::chrono::steady_clock::now();
        const std::size_t work = RunOps(book, ops);
        const auto end = std::chrono::steady_clock::now();

        const double seconds = std::chrono::duration<double>(end - start).count();
        durations.push_back(seconds);

        if (expectedWork != work)
        {
            std::cerr << "Work is inconsistent between runs!" << std::endl;
            return 1;
        }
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