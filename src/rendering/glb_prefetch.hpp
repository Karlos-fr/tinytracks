/**
 * @file glb_prefetch.hpp
 * @brief Déclare la lecture et la validation des GLB du jeu hors du GPU, et leur préchargement
 *        par un fil de travail pendant que le fil principal envoie les modèles précédents au GPU
 *        et dessine l'écran de chargement. Logique pure, sans Raylib.
 */
#pragma once

#include "rendering/material_factors.hpp"

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
#include <stop_token>
#include <thread>
#endif

/** @brief Rendu du jeu : contrat de présentation, calculs d'image sans GPU et backend Raylib. */
namespace tinytracks::rendering {

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
/** @brief Vrai sur le bureau : les GLB sont lus et validés par un fil de travail. */
inline constexpr bool kGlbPrefetchThreaded{true};
#else
/**
 * @brief Faux sous le Web (fils non garantis par la compilation Emscripten) et sous Android (lecture
 *        de l'APK en parallèle non recettée) : chaque GLB est lu à la demande sur le fil principal.
 */
inline constexpr bool kGlbPrefetchThreaded{false};
#endif

/** @brief Taille maximale d'un GLB accepté, en octets. */
inline constexpr std::size_t kGlbMaximumBytes{32U * 1024U * 1024U};
/** @brief Nombre maximal de GLB lus d'avance et pas encore consommés (mémoire bornée). */
inline constexpr std::size_t kGlbPrefetchLookahead{48};

/** @brief GLB lu et validé, prêt à être confié à l'importeur de Raylib. */
struct GlbDocument {
    /** @brief Contenu complet du fichier. */
    std::string bytes;
    /** @brief Facteurs des matières glTF, dans leur ordre (lus dans le JSON du conteneur). */
    std::vector<MaterialFactors> factors;
};

/**
 * @brief Valide un GLB dans le sous-ensemble du jeu (conteneur glTF 2.0, maillages, un tampon
 *        interne, ni textures, ni animations, ni extensions) et relit ses facteurs de matière.
 * @param bytes Contenu complet du fichier, copié dans le résultat.
 * @return Document prêt à charger, ou absence si le conteneur ou son JSON est refusé.
 */
[[nodiscard]] std::optional<GlbDocument> parseGlb(std::string_view bytes);

/**
 * @brief Lecteur de fichier distribué : contenu complet, ou absence si le fichier manque.
 *        Appelé depuis le fil de travail, il ne doit toucher ni à Raylib ni au GPU.
 */
using GlbReader = std::function<std::optional<std::string>(const std::string &path)>;

/**
 * @brief Précharge des GLB dans l'ordre des demandes.
 *
 * Le fil principal demande les chemins dans l'ordre où il chargera les modèles, puis les reprend
 * un à un (take) ; sur le bureau, un fil de travail lit et valide les fichiers d'avance, au plus
 * kGlbPrefetchLookahead à la fois. Le premier accès à un fichier par le processus coûte plusieurs
 * millisecondes sous Windows (antivirus en temps réel) : il quitte ainsi le fil de l'image. Sans
 * fil de travail, take lit le fichier sur place. Le destructeur arrête le fil proprement, même au
 * milieu d'un chargement.
 */
class GlbPrefetcher {
public:
    /**
     * @brief Démarre le préchargeur.
     * @param reader Lecteur des fichiers, appelé sur le fil de travail ; vide : aucun fichier
     *        n'est lu.
     * @param threaded Vrai pour lire sur un fil de travail ; ignoré (faux) si kGlbPrefetchThreaded
     *        est faux.
     * @return Aucun (constructeur).
     */
    explicit GlbPrefetcher(GlbReader reader, bool threaded = kGlbPrefetchThreaded);

    /**
     * @brief Arrête le fil de travail après le fichier en cours et abandonne les demandes.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~GlbPrefetcher();

    /**
     * @brief Interdit la copie du fil de travail et de ses demandes.
     * @param other Préchargeur dont la copie est interdite.
     * @return Aucun (constructeur).
     */
    GlbPrefetcher(const GlbPrefetcher &other) = delete;

    /**
     * @brief Interdit l'affectation du fil de travail et de ses demandes.
     * @param other Préchargeur dont l'affectation est interdite.
     * @return Référence au préchargeur si l'opération était disponible.
     */
    GlbPrefetcher &operator=(const GlbPrefetcher &other) = delete;

    /**
     * @brief Demande la lecture d'un GLB ; un même chemin peut être demandé plusieurs fois.
     * @param path Chemin du fichier, tel qu'il sera passé à take.
     * @return Aucun (void).
     */
    void request(std::string path);

    /**
     * @brief Indique si take(path) peut répondre sans attendre ; une demande pas encore lue
     *        devient prioritaire pour le fil de travail.
     * @param path Chemin demandé.
     * @return Vrai si la plus ancienne demande de ce chemin est lue, si le chemin n'est pas
     *         demandé, ou sans fil de travail.
     */
    [[nodiscard]] bool ready(const std::string &path);

    /**
     * @brief Reprend la plus ancienne demande d'un chemin ; attend sa lecture si nécessaire.
     * @param path Chemin demandé.
     * @return Document validé ; absence si le chemin n'a pas été demandé, si le fichier manque ou
     *         s'il est refusé (le chargeur peut alors relire le fichier lui-même).
     */
    [[nodiscard]] std::optional<GlbDocument> take(const std::string &path);

    /**
     * @brief Abandonne toutes les demandes, après la fin du fichier en cours de lecture.
     * @param none Aucun paramètre.
     * @return Aucun (void).
     */
    void clear();

    /**
     * @brief Donne le nombre de demandes pas encore reprises.
     * @param none Aucun paramètre.
     * @return Demandes en attente, en lecture ou lues.
     */
    [[nodiscard]] std::size_t pending() const;

private:
    /** @brief État d'une demande. */
    enum class SlotState {
        /** @brief Pas encore lue. */
        Queued,
        /** @brief En cours de lecture par le fil de travail. */
        Reading,
        /** @brief Lue (document présent, ou absent si refusée). */
        Done,
    };

    /** @brief Demande de lecture d'un GLB. */
    struct Slot {
        /** @brief Chemin demandé. */
        std::string path;
        /** @brief État de la demande. */
        SlotState state{SlotState::Queued};
        /** @brief Vrai si le fil principal attend cette demande : elle passe avant les autres. */
        bool wanted{};
        /** @brief Document lu, absent tant que la lecture n'a pas réussi. */
        std::optional<GlbDocument> document;
    };

    /**
     * @brief Lit et valide un fichier par le lecteur.
     * @param path Chemin du fichier.
     * @return Document validé, ou absence.
     */
    [[nodiscard]] std::optional<GlbDocument> readDocument(const std::string &path) const;

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    /**
     * @brief Boucle du fil de travail : lit les demandes dans l'ordre, sans dépasser
     *        kGlbPrefetchLookahead fichiers lus d'avance.
     * @param stop Jeton d'arrêt fourni par le fil.
     * @return Aucun (void).
     */
    void work(const std::stop_token &stop);
#endif

    /**
     * @brief Choisit la prochaine demande à lire : une demande attendue d'abord, sinon la plus
     *        ancienne non lue si moins de kGlbPrefetchLookahead fichiers attendent d'être repris.
     * @param none Aucun paramètre.
     * @return Demande à lire, ou slots_.end() ; appelée sous mutex_.
     */
    [[nodiscard]] std::list<Slot>::iterator nextToRead() noexcept;

    /**
     * @brief Compte les demandes lues et pas encore reprises.
     * @param none Aucun paramètre.
     * @return Nombre de demandes à l'état Done ; appelée sous mutex_.
     */
    [[nodiscard]] std::size_t doneCount() const noexcept;

    /** @brief Lecteur des fichiers, immuable après la construction. */
    GlbReader reader_;
    /** @brief Vrai si un fil de travail lit les demandes. */
    bool threaded_{};
    /** @brief Protège slots_ ; les lectures se font hors du verrou. */
    mutable std::mutex mutex_;
    /** @brief Signale une nouvelle demande, une lecture finie ou une place libérée. */
    std::condition_variable_any changed_;
    /** @brief Demandes dans l'ordre ; une liste garde leurs adresses stables pendant la lecture. */
    std::list<Slot> slots_;
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    /** @brief Fil de travail, démarré si threaded_ ; arrêté et rejoint à la destruction. */
    std::jthread worker_;
#endif
};

} // namespace tinytracks::rendering
