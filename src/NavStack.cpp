#include "NavStack.h"

#include <algorithm>
#include <utility>

int NavStack::push(const QString& label, Closer closer)
{
    const int token = m_nextToken++;
    m_entries.push_back(Entry{token, label, std::move(closer)});
    notify();
    return token;
}

bool NavStack::remove(int token)
{
    const auto it = std::find_if(m_entries.begin(), m_entries.end(),
                                 [token](const Entry& e) { return e.token == token; });
    if (it == m_entries.end())
        return false;
    m_entries.erase(it);
    notify();
    return true;
}

bool NavStack::back()
{
    if (m_entries.empty())
        return false;
    // Take the entry OUT before running it (header: why back() pops first).
    // Moving it to a local also keeps the closer alive if it happens to
    // push, remove or reallocate the vector while it runs.
    Entry top = std::move(m_entries.back());
    m_entries.pop_back();
    notify();
    if (top.closer)
        top.closer();
    return true;
}

QString NavStack::topLabel() const
{
    return m_entries.empty() ? QString() : m_entries.back().label;
}

void NavStack::setObserver(Observer observer)
{
    m_observer = std::move(observer);
}

void NavStack::notify()
{
    if (m_observer)
        m_observer(depth());
}

NavStack& NavStack::app()
{
    // A function-local static: built the first time any door asks, exactly
    // once, and torn down after main() returns — after every widget that
    // could still hold a token. (C++ guarantees the construction is
    // thread-safe; this app has one thread anyway.)
    static NavStack instance;
    return instance;
}
