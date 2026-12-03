/**
 * @file keyboard_bindings.cpp
 * @brief Traduit l'état du clavier d'une image en commandes de jeu selon les affectations.
 */
#include "platform/common/keyboard_bindings.hpp"

namespace {

/**
 * @brief Vérifie à la compilation que la table des codes est complète et sans doublon.
 * @param none Aucun paramètre.
 * @return Vrai si chaque touche a un code non nul, distinct des autres.
 */
constexpr bool keyCodesComplete() noexcept {
    const auto &codes = tinytracks::platform::kRaylibKeyCodes;
    for (std::size_t index = 0; index < codes.size(); ++index) {
        if (codes[index] == tinytracks::platform::kNoKeyCode) {
            return false;
        }
        for (std::size_t other = index + 1; other < codes.size(); ++other) {
            if (codes[index] == codes[other]) {
                return false;
            }
        }
    }
    return true;
}

static_assert(keyCodesComplete(), "kRaylibKeyCodes doit couvrir chaque touche une seule fois");

} // namespace

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

/**
 * @brief Indique si une action réaffectable accepte la répétition automatique du clavier.
 * @param action Action examinée.
 * @return Vrai pour accélérer et ralentir.
 */
bool actionRepeats(settings::Action action) noexcept {
    return action == settings::Action::TrainAccelerate ||
           action == settings::Action::TrainDecelerate;
}

/**
 * @brief Calcule les actions déclenchées par l'état du clavier d'une image.
 * @param bindings Affectations courantes.
 * @param sample État du clavier de l'image.
 * @return Indicateur par action, indexé par la valeur de settings::Action.
 */
std::array<bool, settings::kActionCount> triggeredActions(const settings::KeyBindings &bindings,
                                                          const KeyboardSample &sample) noexcept {
    std::array<bool, settings::kActionCount> triggered{};
    for (const auto action : settings::allActions()) {
        const bool repeats = actionRepeats(action);
        for (const auto &chord : bindings.chords(action)) {
            if (!chord || chord->control != sample.control) {
                continue;
            }
            const auto index = static_cast<std::size_t>(chord->key);
            if (index >= settings::kKeyCount) {
                continue;
            }
            if (sample.pressed.test(index) || (repeats && sample.repeated.test(index))) {
                triggered[static_cast<std::size_t>(action)] = true;
            }
        }
    }
    return triggered;
}

/**
 * @brief Remplit les commandes clavier d'un échantillon brut selon les affectations.
 * @param bindings Affectations courantes.
 * @param sample État du clavier de l'image.
 * @param raw Échantillon complété sur place.
 * @return Aucun (void).
 */
void applyKeyboard(const settings::KeyBindings &bindings, const KeyboardSample &sample,
                   RawInput &raw) noexcept {
    using settings::Action;
    const auto triggered = triggeredActions(bindings, sample);
    const auto fired = [&triggered](Action action) {
        return triggered[static_cast<std::size_t>(action)];
    };
    raw.cancel = sample.escape;
    raw.fine = sample.shift;
    raw.rotate = fired(Action::Rotate);
    raw.remove = fired(Action::Remove);
    raw.recenter = fired(Action::RecenterCamera);
    raw.trainAccelerate = fired(Action::TrainAccelerate);
    raw.trainDecelerate = fired(Action::TrainDecelerate);
    raw.trainStop = fired(Action::TrainStop);
    raw.copy = fired(Action::Copy);
    raw.paste = fired(Action::Paste);
    raw.undo = fired(Action::Undo);
    raw.redo = fired(Action::Redo);
    raw.contemplate = fired(Action::Contemplate);
}

} // namespace tinytracks::platform
