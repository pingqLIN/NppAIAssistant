#pragma once

// Snapshot primitive for modal settings editors. The caller owns the editable
// draft; this object owns the last successfully applied snapshot.
template <typename T>
class SettingsTransaction {
public:
  void begin(const T &initial) {
    appliedSnapshot_ = initial;
    initialized_ = true;
    dirty_ = false;
  }

  void markDirty() { dirty_ = true; }

  void markApplied(const T &currentDraft) {
    appliedSnapshot_ = currentDraft;
    initialized_ = true;
    dirty_ = false;
  }

  void discard(T &draft) {
    if (initialized_) draft = appliedSnapshot_;
    dirty_ = false;
  }

  bool initialized() const { return initialized_; }
  bool dirty() const { return dirty_; }

  T &appliedSnapshot() { return appliedSnapshot_; }
  const T &appliedSnapshot() const { return appliedSnapshot_; }

private:
  T appliedSnapshot_{};
  bool initialized_ = false;
  bool dirty_ = false;
};
