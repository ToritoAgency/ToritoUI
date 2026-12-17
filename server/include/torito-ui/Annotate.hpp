#ifndef TORITO_UI_ANNOTATE_HPP
#define TORITO_UI_ANNOTATE_HPP

#include <torito-ui/Common.hpp>

/**
 * @brief Name the API a call or jump reaches, following import pointers and one jump thunk.
 * @param engine Loaded or paused engine.
 * @param instruction Call or jump instruction.
 * @return "module!function", or nothing when the target is not a known export.
 */
[[nodiscard]] std::optional<std::string> apiTarget(torito::Engine& engine, const torito::InstructionData& instruction);

/**
 * @brief Serialize instructions with API names, parameter names and known argument values.
 * @param engine Loaded or paused engine.
 * @param instructions Consecutive instructions.
 * @return One JSON object per instruction.
 */
[[nodiscard]] nlohmann::json annotate(torito::Engine& engine, const std::vector<torito::InstructionData>& instructions);

#endif
