// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// bc's bcFunction<Sig, N>: a copyable type-erased callable with N pointers of inline storage. The
// internals (_bcFunctionBase, _bcCopyableFunctionImpl, ...) are bc library code instantiated in the
// tools' objects, not tool logic; std::function gives the same call behaviour.
#pragma once
#include <functional>
#include <utility>

template <class Sig, int N> class bcFunction;

template <class R, class... A, int N> class bcFunction<R(A...), N> {
    std::function<R(A...)> m_target;

public:
    bcFunction() = default;
    template <class F> bcFunction(F f) : m_target(std::move(f)) {}
    R operator()(A... args) const { return m_target(std::forward<A>(args)...); }
    explicit operator bool() const { return (bool)m_target; }
};
