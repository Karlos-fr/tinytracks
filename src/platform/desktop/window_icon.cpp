/**
 * @file window_icon.cpp
 * @brief Pose l'icône de la fenêtre du bureau depuis l'image distribuée dans assets/branding.
 */
#include "platform/desktop/window_icon.hpp"

#include <raylib.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <vector>

/** @brief Contrats et services des plateformes hôtes : fichiers, stockage, entrées. */
namespace tinytracks::platform {

#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
namespace {

/** @brief Côtés, en pixels, des réductions de l'icône proposées au système avec la source. */
constexpr std::array<int, 5> kWindowIconSizes{16, 24, 32, 48, 64};

/** @brief Images Raylib possédées, libérées à la destruction (RAII). */
class OwnedImages {
public:
    /**
     * @brief Prépare une liste vide.
     * @param none Aucun paramètre.
     * @return Aucun (constructeur).
     */
    OwnedImages() = default;

    /**
     * @brief Interdit la copie : chaque image n'a qu'un propriétaire.
     * @param other Liste à copier.
     * @return Aucun (constructeur).
     */
    OwnedImages(const OwnedImages &other) = delete;

    /**
     * @brief Interdit l'affectation par copie.
     * @param other Liste à copier.
     * @return Aucun (supprimé).
     */
    OwnedImages &operator=(const OwnedImages &other) = delete;

    /**
     * @brief Libère les pixels de toutes les images.
     * @param none Aucun paramètre.
     * @return Aucun (destructeur).
     */
    ~OwnedImages() {
        for (const Image &image : images_) {
            UnloadImage(image);
        }
    }

    /**
     * @brief Réserve la place de plusieurs images, pour qu'adopt n'alloue plus.
     * @param count Nombre d'images attendues.
     * @return Aucun (void).
     */
    void reserve(std::size_t count) {
        images_.reserve(count);
    }

    /**
     * @brief Prend possession d'une image valide ; une image vide est ignorée.
     * @param image Image dont les pixels sont désormais libérés par cette liste.
     * @return Aucun (void).
     */
    void adopt(const Image &image) {
        if (image.data != nullptr) {
            images_.push_back(image);
        }
    }

    /**
     * @brief Donne les images possédées, pour SetWindowIcons.
     * @param none Aucun paramètre.
     * @return Images, dans l'ordre d'adoption.
     */
    [[nodiscard]] std::vector<Image> &images() noexcept {
        return images_;
    }

private:
    /** @brief Images possédées. */
    std::vector<Image> images_;
};

} // namespace
#endif

/**
 * @brief Donne à la fenêtre ouverte l'icône de la locomotive, en plusieurs tailles.
 * @param none Aucun paramètre.
 * @return Vrai si l'icône a été posée.
 */
bool applyWindowIcon() {
#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
    return false;
#else
    if (!IsWindowReady()) {
        return false;
    }
    const auto path = std::filesystem::path(GetApplicationDirectory()) / "assets" / "branding" /
                      "icon_window.png";
    if (!FileExists(path.string().c_str())) {
        return false;
    }
    OwnedImages icons;
    icons.reserve(kWindowIconSizes.size() + 1);
    Image source = LoadImage(path.string().c_str());
    if (source.data == nullptr) {
        return false;
    }
    // GLFW exige des pixels RGBA 8 bits. La source (128 pixels) est elle-même proposée.
    ImageFormat(&source, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    icons.adopt(source);
    for (const int size : kWindowIconSizes) {
        if (size < source.width) {
            Image copy = ImageCopy(source);
            ImageResize(&copy, size, size);
            icons.adopt(copy);
        }
    }
    auto &images = icons.images();
    SetWindowIcons(images.data(), static_cast<int>(images.size()));
    return true;
#endif
}

} // namespace tinytracks::platform
