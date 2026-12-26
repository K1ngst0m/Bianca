#pragma once
namespace bianca {
// A trusted host supplies a private checkpoint path. This never rewinds the
// memory card. Load requires a matching program, card, profile and settings.
enum class Operation { save, restore };
using Completion = void (*)(bool restoring, bool success);
// Returns false for an invalid request or another operation in progress.
// The completion runs on the simulation thread after translated code returns.
bool checkpoint(Operation, const char *path, Completion);
} // namespace bianca
