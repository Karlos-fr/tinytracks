/**
 * @file key_glyphs.hpp
 * @brief Déclare le fournisseur des libellés de touche selon la disposition réelle du clavier,
 *        implémenté par chaque plateforme.
 */
#pragma once

#include "settings/key_bindings.hpp"

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Construit le fournisseur des libellés de touche de la plateforme courante.
 *
 * Sous Windows, il interroge la disposition active du clavier à chaque appel (un changement de
 * disposition est donc suivi) : sur un clavier AZERTY, la position settings::Key::Q donne
 * « A ». Les autres plateformes gardent pour l'instant les glyphes QWERTY par défaut.
 * @param none Aucun paramètre.
 * @return Fournisseur utilisable par settings::chordLabel, vide sans traduction disponible.
 */
[[nodiscard]] settings::KeyGlyphProvider makeKeyGlyphProvider();

} // namespace tinytracks::platform
