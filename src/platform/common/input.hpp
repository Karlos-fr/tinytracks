/**
 * @file input.hpp
 * @brief Normalise souris et contacts tactiles en actions communes.
 */
#pragma once

#include "core/geometry.hpp"
#include "settings/key_bindings.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/** @brief Entrées brutes échantillonnées par le lanceur. */
struct RawInput {
    /** @brief Position de la souris ou du premier contact. */
    core::Vec2 pointer{};
    /** @brief Position du second contact. */
    core::Vec2 secondTouch{};
    /** @brief Nombre de contacts actifs. */
    int touchCount{};
    /** @brief Horloge monotone de l'échantillon, en secondes (appui long tactile, N7.3). */
    double seconds{};
    /** @brief Bouton principal de la souris. */
    bool primaryDown{};
    /** @brief Bouton de déplacement de la caméra. */
    bool panDown{};
    /** @brief Bouton d'orbite de la caméra. */
    bool orbitDown{};
    /** @brief Molette positive pour rapprocher la caméra. */
    double wheel{};
    /** @brief Demande ponctuelle de recentrage au clavier. */
    bool recenter{};
    /** @brief Demande ponctuelle d'annulation au clavier. */
    bool cancel{};
    /** @brief Rotation ponctuelle de la pièce à poser. */
    bool rotate{};
    /** @brief Suppression ponctuelle de la pièce sélectionnée. */
    bool remove{};
    /** @brief Commande ponctuelle d'accélération de la locomotive (flèche haut, clavier). */
    bool trainAccelerate{};
    /** @brief Commande ponctuelle de ralentissement puis de recul (flèche bas, clavier). */
    bool trainDecelerate{};
    /** @brief Commande ponctuelle d'arrêt de la locomotive (barre d'espace, clavier). */
    bool trainStop{};
    /** @brief Modificateur de précision maintenu (Maj) : rotation fine de 22,5 degrés. */
    bool fine{};
    /** @brief Copie ponctuelle de la sélection (Ctrl+C, Ctrl gauche ou droit). */
    bool copy{};
    /** @brief Collage ponctuel du presse-papiers (Ctrl+V, Ctrl gauche ou droit). */
    bool paste{};
    /** @brief Annulation ponctuelle de la dernière modification (Ctrl+Z par défaut). */
    bool undo{};
    /** @brief Rétablissement ponctuel de la dernière annulation (Ctrl+Y par défaut). */
    bool redo{};
    /** @brief Entrée ponctuelle dans le mode contemplation (V par défaut, P8.B3). */
    bool contemplate{};
    /**
     * @brief Première touche appuyée à cette image avec l'état de Ctrl, réservées comprises,
     *        pour la navigation et la capture du menu Options ; absence si aucune.
     */
    std::optional<settings::KeyChord> pressedKey;
};

/** @brief Actions indépendantes du type de périphérique. */
struct InputActions {
    /** @brief Position de l'interaction principale. */
    core::Vec2 pointer{};
    /** @brief Début de l'interaction principale. */
    bool pressed{};
    /** @brief Interaction principale maintenue. */
    bool down{};
    /** @brief Fin de l'interaction principale. */
    bool released{};
    /** @brief Clic ou tap sans déplacement significatif. */
    bool tap{};
    /** @brief Déplacement écran demandé à la caméra. */
    core::Vec2 pan{};
    /** @brief Rotation écran demandée à la caméra. */
    core::Vec2 orbit{};
    /** @brief Variation logarithmique du zoom, positive pour rapprocher. */
    double zoom{};
    /** @brief Recentrage demandé. */
    bool recenter{};
    /** @brief Annulation demandée. */
    bool cancel{};
    /** @brief Rotation de la pièce à poser demandée. */
    bool rotate{};
    /** @brief Suppression de la pièce sélectionnée demandée. */
    bool remove{};
    /** @brief Accélération de la locomotive demandée. */
    bool trainAccelerate{};
    /** @brief Ralentissement ou recul de la locomotive demandé. */
    bool trainDecelerate{};
    /** @brief Arrêt de la locomotive demandé. */
    bool trainStop{};
    /** @brief Clic secondaire bref, sans glissement : rotation de la pièce à poser. */
    bool secondaryTap{};
    /** @brief Modificateur de précision maintenu (Maj). */
    bool fine{};
    /** @brief Vrai si le geste vient d'un écran tactile (un glissement y déplace la caméra). */
    bool touch{};
    /** @brief Copie de la sélection demandée. */
    bool copy{};
    /** @brief Collage du presse-papiers demandé. */
    bool paste{};
    /** @brief Annulation de la dernière modification du circuit demandée. */
    bool undo{};
    /** @brief Rétablissement de la dernière modification annulée demandé. */
    bool redo{};
    /** @brief Entrée dans le mode contemplation demandée. */
    bool contemplate{};
    /** @brief Première touche appuyée à cette image avec l'état de Ctrl, ou absence. */
    std::optional<settings::KeyChord> key;
};

/** @brief Durée d'un appui long tactile immobile, en secondes (N7.3). */
inline constexpr double kLongPressSeconds = 0.5;

/** @brief Déplacement d'orbite équivalent à un radian de rotation à deux doigts, en pixels. */
inline constexpr double kTwistOrbitPixels = 180.0;

/**
 * @brief Reconnaît les gestes sans déclencher de clic synthétique après un toucher.
 *
 * Tactile (N7.3) : un doigt glisse la caméra, deux doigts la déplacent, la pincent (zoom) et la
 * tournent (orbite) ; un appui long immobile devient un appui de souris, si bien que le glissement
 * qui suit soulève la pièce visée comme à la souris.
 */
class InputMapper {
public:
    /**
     * @brief Transforme un échantillon brut en actions d'une image.
     * @param raw État des entrées en pixels logiques.
     * @return Actions de cette image.
     */
    [[nodiscard]] InputActions map(const RawInput &raw) noexcept {
        InputActions result{};
        const bool touch = raw.touchCount > 0;
        const bool wasTouch = previous_.touchCount > 0;
        if (touch) {
            suppressMouse_ = true;
        } else if (!wasTouch && !raw.primaryDown) {
            suppressMouse_ = false;
        }
        const bool down = touch || (!suppressMouse_ && raw.primaryDown);
        result.pointer = wasTouch && !touch ? previous_.pointer : raw.pointer;
        result.pressed = down && !wasDown_;
        result.down = down;
        result.released = !down && wasDown_;
        result.recenter = raw.recenter;
        result.cancel = raw.cancel;
        result.rotate = raw.rotate;
        result.remove = raw.remove;
        result.trainAccelerate = raw.trainAccelerate;
        result.trainDecelerate = raw.trainDecelerate;
        result.trainStop = raw.trainStop;
        result.fine = raw.fine;
        result.copy = raw.copy;
        result.paste = raw.paste;
        result.undo = raw.undo;
        result.redo = raw.redo;
        result.contemplate = raw.contemplate;
        result.key = raw.pressedKey;
        result.touch = touch || wasTouch;
        const core::Vec2 delta{raw.pointer.x - previous_.pointer.x,
                               raw.pointer.y - previous_.pointer.y};
        if (result.pressed) {
            origin_ = result.pointer;
            tapCandidate_ = true;
            pressSeconds_ = raw.seconds;
        }
        if (raw.touchCount > 1 || previous_.touchCount > 1 ||
            (down &&
             std::hypot(result.pointer.x - origin_.x, result.pointer.y - origin_.y) > 6.0)) {
            tapCandidate_ = false;
        }
        // Appui long immobile d'un seul doigt : nouvel appui, traité dès lors comme la souris.
        // Le relâchement sans glissement reste un tap : un toucher lent (ou une image lente,
        // comme sur l'émulateur) active donc toujours un bouton, comme un clic de souris.
        if (touch && raw.touchCount == 1 && tapCandidate_ && !longPress_ &&
            raw.seconds - pressSeconds_ >= kLongPressSeconds) {
            longPress_ = true;
            result.pressed = true;
        }
        // Un second doigt annule l'appui long : le geste redevient pincement et orbite.
        if (raw.touchCount > 1) {
            longPress_ = false;
        }
        if (longPress_) {
            result.touch = false;
        }
        if (touch && wasTouch && raw.touchCount == 1 && previous_.touchCount == 1 &&
            !tapCandidate_ && !longPress_) {
            result.pan = delta;
        }
        if (raw.touchCount == 2 && previous_.touchCount == 2) {
            result.pan = {(delta.x + raw.secondTouch.x - previous_.secondTouch.x) * 0.5,
                          (delta.y + raw.secondTouch.y - previous_.secondTouch.y) * 0.5};
            const double before = std::hypot(previous_.pointer.x - previous_.secondTouch.x,
                                             previous_.pointer.y - previous_.secondTouch.y);
            const double after =
                std::hypot(raw.pointer.x - raw.secondTouch.x, raw.pointer.y - raw.secondTouch.y);
            if (before > 1.0 && after > 1.0) {
                result.zoom = std::clamp(std::log(after / before), -0.5, 0.5);
                // Rotation de la droite qui joint les deux doigts : orbite horizontale.
                const double turn =
                    std::remainder(std::atan2(raw.secondTouch.y - raw.pointer.y,
                                              raw.secondTouch.x - raw.pointer.x) -
                                       std::atan2(previous_.secondTouch.y - previous_.pointer.y,
                                                  previous_.secondTouch.x - previous_.pointer.x),
                                   2.0 * std::acos(-1.0));
                result.orbit = {std::clamp(turn, -0.5, 0.5) * kTwistOrbitPixels, 0.0};
            }
        } else if (!touch && !wasTouch && !suppressMouse_) {
            if (raw.panDown && previous_.panDown) {
                result.pan = delta;
            }
            // Le clic secondaire reste un clic tant qu'il ne glisse pas de plus de 6 pixels :
            // l'orbite ne démarre qu'au-delà, pour qu'un clic bref ne bouge pas la caméra.
            if (raw.orbitDown && !previous_.orbitDown) {
                secondaryOrigin_ = raw.pointer;
                secondaryCandidate_ = true;
            }
            if (raw.orbitDown && std::hypot(raw.pointer.x - secondaryOrigin_.x,
                                            raw.pointer.y - secondaryOrigin_.y) > 6.0) {
                secondaryCandidate_ = false;
            }
            if (raw.orbitDown && previous_.orbitDown && !secondaryCandidate_) {
                result.orbit = delta;
            }
            if (!raw.orbitDown && previous_.orbitDown) {
                result.secondaryTap = secondaryCandidate_;
                secondaryCandidate_ = false;
            }
            result.zoom = std::clamp(raw.wheel * 0.12, -0.5, 0.5);
        }
        if (result.released) {
            result.tap = tapCandidate_ && std::hypot(result.pointer.x - origin_.x,
                                                     result.pointer.y - origin_.y) <= 6.0;
            tapCandidate_ = false;
            longPress_ = false;
        }
        previous_ = raw;
        wasDown_ = down;
        return result;
    }

    /**
     * @brief Oublie les gestes en cours après une perte de focus.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void reset() noexcept {
        *this = InputMapper{};
    }

private:
    /** @brief Dernier échantillon brut. */
    RawInput previous_{};
    /** @brief Position initiale du geste principal. */
    core::Vec2 origin_{};
    /** @brief État précédent du geste principal. */
    bool wasDown_{};
    /** @brief Geste pouvant encore être interprété comme un tap. */
    bool tapCandidate_{};
    /** @brief Instant de l'appui principal, en secondes de l'horloge des échantillons. */
    double pressSeconds_{};
    /** @brief Appui long tactile en cours : le geste est traité comme celui de la souris. */
    bool longPress_{};
    /** @brief Ignore les boutons souris émulés par le tactile. */
    bool suppressMouse_{};
    /** @brief Position où le clic secondaire a commencé. */
    core::Vec2 secondaryOrigin_{};
    /** @brief Clic secondaire pouvant encore être interprété comme un clic bref. */
    bool secondaryCandidate_{};
};

} // namespace tinytracks::platform
