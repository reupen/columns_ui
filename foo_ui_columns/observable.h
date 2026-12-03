#pragma once

namespace cui::utils {

template <typename Value>
requires std::copy_constructible<Value> && std::equality_comparable<Value>
class Observable {
    struct Observer {
        std::move_only_function<void(const Value&)> callback;
        const void* tag{};
    };

    struct State {
        State() = default;
        explicit State(Value value_) : value(std::move(value_)) {}
        Value value{};
        std::vector<std::shared_ptr<Observer>> observers;
    };

public:
    using value_type = Value;
    using Callback = std::move_only_function<void(const Value&)>;

    /**
     * Allowed to outlive the observable.
     */
    class Subscription {
    public:
        Subscription() = default;
        Subscription(const Subscription&) = delete;
        Subscription& operator=(const Subscription&) = delete;

        Subscription(Subscription&& other) noexcept
            : m_state(std::move(other.m_state))
            , m_observer(std::move(other.m_observer))
        {
        }

        Subscription& operator=(Subscription&& other) noexcept
        {
            if (this != &other) {
                reset();
                m_state = std::move(other.m_state);
                m_observer = std::move(other.m_observer);
            }
            return *this;
        }

        ~Subscription() { reset(); }

        void reset() noexcept
        {
            auto state = m_state.lock();
            auto observer = m_observer.lock();
            if (state && observer) {
                // Stop any more callbacks being triggered if there are remaining references
                // to the subscription
                observer->callback = {};
                std::erase(state->observers, observer);
            }
            m_state.reset();
            m_observer.reset();
        }

        explicit operator bool() const noexcept { return !m_observer.expired(); }

    private:
        friend class Observable;
        Subscription(std::weak_ptr<State> state, std::weak_ptr<Observer> observer)
            : m_state(std::move(state))
            , m_observer(std::move(observer))
        {
        }

        std::weak_ptr<State> m_state;
        std::weak_ptr<Observer> m_observer;
    };

    Observable() : m_state(std::make_shared<State>()) {}
    explicit Observable(Value initial) : m_state(std::make_shared<State>(std::move(initial))) {}

    // Note: Copying only copies the value (not the current subscriptions)
    Observable(const Observable& other) : Observable(other.get()) {}

    // Note: Moving only moves the value (not the current subscriptions)
    Observable(Observable&& other) noexcept : Observable(std::move(other.m_state->value)) {}

    Observable& operator=(const Observable& other)
    {
        set(other.get());
        return *this;
    }

    Observable& operator=(Observable&& other) noexcept
    {
        if (this != &other)
            set(std::move(other.m_state->value));
        return *this;
    }

    const Value& get() const { return m_state->value; }
    operator const Value&() const { return get(); }

    void set(auto&& value, const void* tag = nullptr)
    {
        if (value == m_state->value)
            return;

        m_state->value = std::forward<decltype(value)>(value);
        notify(tag);
    }

    Observable& operator=(auto&& value)
    {
        set(std::forward<decltype(value)>(value));
        return *this;
    }

    template <typename Invokable>
    void modify(Invokable&& invokable, const void* tag = nullptr)
    {
        Value before = m_state->value;
        std::forward<Invokable>(invokable)(m_state->value);

        if (before != m_state->value)
            notify(tag);
    }

    [[nodiscard]] Subscription subscribe(const void* tag, Callback callback)
    {
        auto observer = std::make_shared<Observer>();
        observer->callback = std::move(callback);
        observer->tag = tag;
        m_state->observers.push_back(observer);
        return Subscription(m_state, observer);
    }

    [[nodiscard]] Subscription bind(const void* tag, Callback callback)
    {
        callback(m_state->value);
        return subscribe(tag, std::move(callback));
    }

private:
    void notify(const void* tag = nullptr)
    {
        // This protects against a callback destroying the observable,
        // mutating it or unsubscribing from it.
        auto state = m_state;
        auto snapshot = state->observers;
        for (auto& observer : snapshot) {
            if (observer->callback && (!tag || observer->tag != tag))
                observer->callback(state->value);
        }
    }

    std::shared_ptr<State> m_state;
};

namespace detail {

template <typename>
struct ObservableValue;

template <typename Value>
struct ObservableValue<Observable<Value>> {
    using type = Value;
};

} // namespace detail

template <typename Observable_>
using observable_value_t = detail::ObservableValue<std::remove_cvref_t<Observable_>>::type;

class Subscriptions {
    template <typename Subscription_>
    struct SubscriptionToken final : mmh::EventToken {
        explicit SubscriptionToken(Subscription_ subscription_) : subscription(std::move(subscription_)) {}
        Subscription_ subscription;
    };

public:
    Subscriptions() = default;
    Subscriptions(const Subscriptions&) = delete;
    Subscriptions& operator=(const Subscriptions&) = delete;
    Subscriptions(Subscriptions&&) noexcept = default;

    Subscriptions& operator=(Subscriptions&& other) noexcept
    {
        if (this != &other) {
            clear();
            m_items = std::move(other.m_items);
        }
        return *this;
    }

    ~Subscriptions() { clear(); }

    template <typename Subscription_>
    void add(Subscription_&& subscription)
    {
        using DecayedSub = std::decay_t<Subscription_>;
        m_items.push_back(
            std::make_unique<SubscriptionToken<DecayedSub>>(DecayedSub(std::forward<Subscription_>(subscription))));
    }

    template <typename Observable_, typename Function>
    void subscribe(Observable_& observable, const void* tag, Function&& callback)
    {
        add(observable.subscribe(tag, std::forward<Function>(callback)));
    }

    template <typename Observable_, typename Function>
    void bind(Observable_& observable, const void* tag, Function&& callback)
    {
        add(observable.bind(tag, std::forward<Function>(callback)));
    }

    void clear() noexcept
    {
        while (!m_items.empty())
            m_items.pop_back();
    }

    bool empty() const noexcept { return m_items.empty(); }
    size_t size() const noexcept { return m_items.size(); }

private:
    std::vector<mmh::EventToken::Ptr> m_items;
};

} // namespace cui::utils

namespace fbh::fcl {

template <typename Value>
void fcl_write_item(Writer& writer, unsigned id, const cui::utils::Observable<Value>& item)
{
    writer.write_item(id, item.get());
}

template <typename Value, typename... Args>
requires requires(Reader& reader, cui::utils::Observable<Value>& item, Args&&... args) {
    item = reader.read_item<Value>(std::forward<Args>(args)...);
}
void fcl_read_item(Reader& reader, cui::utils::Observable<Value>& item, Args&&... args)
{
    item = reader.read_item<Value>(std::forward<Args>(args)...);
}

} // namespace fbh::fcl
