/**
 * @file editor_helpers.hpp
 * @brief Aides de recette de l'éditeur : viser, taper, soulever et glisser à la verticale d'un
 *        point du sol (comme un pointeur vu de dessus), et retrouver une pièce de la palette.
 */
#pragma once

#include "core/geometry.hpp"
#include "core/identifiers.hpp"
#include "editor/editor_controller.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string_view>

/** @brief Outils communs aux tests du cœur. */
namespace tinytracks::testing {

/**
 * @brief Donne le rayon vertical qui vise un point du sol.
 * @param ground Point du sol ; sa hauteur est ignorée.
 * @return Rayon de core::verticalRay, ou absence sans point.
 */
[[nodiscard]] inline std::optional<core::Ray> rayAbove(std::optional<core::Vec3> ground) noexcept {
    if (!ground) {
        return std::nullopt;
    }
    return core::verticalRay(*ground);
}

/**
 * @brief Recalcule l'aperçu de pose sous un point du sol visé à la verticale.
 * @param editor Éditeur testé.
 * @param ground Point du sol visé, ou absence (pointeur capturé par l'interface).
 * @return Aucun (void).
 */
inline void aimAt(editor::EditorController &editor, std::optional<core::Vec3> ground) {
    editor.aimPreview(rayAbove(ground));
}

/**
 * @brief Tape à la verticale d'un point du sol : pose de l'aperçu ou sélection.
 * @param editor Éditeur testé, dont l'aperçu a été visé à la même image.
 * @param ground Point du sol touché, ou absence hors du plateau.
 * @param toggle Vrai pour ajouter ou retirer la pièce touchée de la sélection (Maj).
 * @return Faux uniquement si le graphe devient incohérent.
 */
[[nodiscard]] inline bool tapAt(editor::EditorController &editor, std::optional<core::Vec3> ground,
                                bool toggle = false) {
    return editor.tapAlong(rayAbove(ground), toggle);
}

/**
 * @brief Soulève la sélection à partir de la pièce sous un point du sol.
 * @param editor Éditeur testé.
 * @param grab Point du sol saisi, en unités du monde.
 * @param locked Pièces qui portent la locomotive.
 * @return Succès ou motif du refus, comme EditorController::beginMoveAlong.
 */
[[nodiscard]] inline std::expected<void, editor::MoveRefusal>
liftAt(editor::EditorController &editor, railway::RailPoint grab,
       std::span<const core::InstanceId> locked) {
    return editor.beginMoveAlong(core::verticalRay({grab.x, 0.0, grab.z}), locked);
}

/**
 * @brief Fait suivre au groupe en main un point du sol visé à la verticale.
 * @param editor Éditeur testé.
 * @param point Point du sol visé, en unités du monde.
 * @return Aucun (void).
 */
inline void dragTo(editor::EditorController &editor, railway::RailPoint point) {
    editor.updateMoveAlong(core::verticalRay({point.x, 0.0, point.z}));
}

/**
 * @brief Indique si une pièce fait partie de la sélection de l'éditeur.
 * @param editor Éditeur testé.
 * @param id Identifiant de l'instance.
 * @return Vrai si la pièce est sélectionnée.
 */
[[nodiscard]] inline bool isSelected(const editor::EditorController &editor, core::InstanceId id) {
    return std::ranges::find(editor.selection(), id) != editor.selection().end();
}

/**
 * @brief Retrouve la position d'un type dans la palette.
 * @param type Identifiant catalogue recherché.
 * @return Index dans editor::kPalettePieces, ou absence si le type n'y figure pas.
 */
[[nodiscard]] inline std::optional<std::size_t> paletteIndex(std::string_view type) {
    const auto found = std::ranges::find(editor::kPalettePieces, type);
    if (found == editor::kPalettePieces.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - editor::kPalettePieces.begin());
}

} // namespace tinytracks::testing
