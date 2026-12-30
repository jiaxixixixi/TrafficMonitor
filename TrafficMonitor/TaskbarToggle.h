#pragma once

namespace taskbar {

constexpr unsigned kTop = 1;
constexpr unsigned kBottom = 3;

struct State {
    unsigned actualEdge;
    unsigned storedEdge;
};

enum class Result {
    Success,
    Unavailable,
    NotHorizontal,
    WriteFailed,
    ApplyFailedRestored,
    ApplyFailedRestoreFailed,
    Superseded,
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual bool ReadState(State& state) = 0;
    virtual bool ReadStoredEdge(unsigned& edge) = 0;
    virtual bool WriteStoredEdge(unsigned edge) = 0;
    virtual bool ApplyEdge(unsigned edge) = 0;
    virtual bool WaitForEdge(unsigned edge) = 0;
};

constexpr bool IsHorizontal(unsigned edge) {
    return edge == kTop || edge == kBottom;
}

// Read the live edge on every invocation: settings can change outside this program.
inline Result Toggle(Backend& backend) {
    State before{};
    if (!backend.ReadState(before)) {
        return Result::Unavailable;
    }
    if (!IsHorizontal(before.actualEdge) || !IsHorizontal(before.storedEdge)) {
        return Result::NotHorizontal;
    }
    const unsigned target = before.actualEdge == kTop ? kBottom : kTop;
    if (!backend.WriteStoredEdge(target)) {
        return Result::WriteFailed;
    }
    const bool applied = backend.ApplyEdge(target) && backend.WaitForEdge(target);
    unsigned current{};
    if (!backend.ReadStoredEdge(current)) {
        return Result::ApplyFailedRestoreFailed;
    }
    // Do not undo an external settings change made while Explorer was updating.
    if (current != target) {
        return Result::Superseded;
    }
    if (applied) {
        return Result::Success;
    }
    if (!backend.WriteStoredEdge(before.storedEdge)) {
        return Result::ApplyFailedRestoreFailed;
    }
    const bool restored = backend.ApplyEdge(before.actualEdge) &&
                          backend.WaitForEdge(before.actualEdge);
    return restored ? Result::ApplyFailedRestored : Result::ApplyFailedRestoreFailed;
}

}  // namespace taskbar
