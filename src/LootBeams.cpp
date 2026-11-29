#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ll/api/Config.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/render/UIRenderEvent.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/service/TargetedBedrock.h"
#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/IClientInstance.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/gui/CaretMeasureData.h"
#include "mc/client/gui/FontHandle.h"
#include "mc/client/gui/TextMeasureData.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/RenderMaterialGroup.h"
#include "mc/client/renderer/SupplementaryFieldAutoGenerationMode.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/core_graphics/enums/PrimitiveMode.h"
#include "mc/deps/input/RectangleArea.h"
#include "mc/deps/minecraft_renderer/renderer/MaterialPtr.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/minecraft_renderer/resources/ClientTexture.h"
#include "mc/deps/minecraft_renderer/resources/OffscreenCaptureDescription.h"
#include "mc/deps/minecraft_renderer/resources/ServerTexture.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/deps/renderer/MatrixStack.h"
#include "mc/world/actor/ActorType.h"
#include "mc/world/actor/item/ItemActor.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/Rarity.h"
#include "mc/world/level/Level.h"

namespace lootbeams {

struct Config {
    int   version                = 2;
    bool  enabled                = true;
    bool  showCommon             = true;
    bool  useCustomNameColor     = true;
    bool  fadeNearPlayer         = true;
    float renderDistance         = 24.0f;
    float beamRadius             = 1.0f;
    float beamHeight             = 1.0f;
    float beamYOffset            = 0.0f;
    float beamAlpha              = 0.85f;
    bool  renderNametags         = true;
    bool  renderNametagsOnLook   = true;
    bool  renderStackCount       = true;
    float nametagLookSensitivity = 0.025f;
    float nametagScale           = 1.0f;
    float nametagYOffset         = 0.75f;
};

namespace {

using ll::event::AfterUIRenderEvent;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto        kSnapshotLifetime = 250ms;
constexpr std::size_t kMaxBeams         = 128;
constexpr std::size_t kMaxNametags      = 32;
constexpr float       kPi               = 3.14159265359f;

struct Beam {
    Vec3     offset;
    float    distanceSquared;
    unsigned rgb;
    float    alpha;
};

struct Nametag {
    Vec3        anchor;
    std::string text;
    unsigned    rgb;
};

struct CameraFrame {
    LevelRendererPlayer const* renderer;
    Clock::time_point          captured;
    glm::vec3                  right, up, forward;
    float                      horizontalScale, verticalScale;
    Vec3                       position;
};

struct NametagSnapshot {
    Level const*         level;
    int                  dimension;
    Clock::time_point    captured;
    CameraFrame          camera;
    std::vector<Nametag> tags;
};

Config                       settings;
std::atomic_bool             active{false};
std::atomic_bool             renderErrorLogged{false};
Clock::time_point const      startTime = Clock::now();
std::mutex                   overlayMutex;
std::optional<CameraFrame>   waitingCamera;
std::shared_ptr<NametagSnapshot const> nametagSnapshot;

bool finite(Vec3 const& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

std::optional<unsigned> customNameColor(std::string_view name) {
    constexpr std::string_view            codes = "0123456789abcdef";
    constexpr std::array<unsigned, 16>    colors{
        0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xffaa00, 0xaaaaaa,
        0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff,
    };
    constexpr std::string_view section = "\xc2\xa7";
    while (name.starts_with(section) && name.size() > section.size()) {
        char code = name[section.size()];
        if (code >= 'A' && code <= 'Z') code += 'a' - 'A';
        auto const index = codes.find(code);
        if (index != std::string_view::npos) return colors[index];
        if (code == 'r') break;
        name.remove_prefix(section.size() + 1);
    }
    return std::nullopt;
}

std::string stripFormatting(std::string_view text) {
    constexpr std::string_view section = "\xc2\xa7";
    std::string                out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        if (i + section.size() < text.size() && text.substr(i, section.size()) == section
            && static_cast<unsigned char>(text[i + section.size()]) < 0x80) {
            i += section.size() + 1;
            continue;
        }
        char ch = text[i++];
        if (ch == '\n' || ch == '\r') ch = ' ';
        out.push_back(ch);
    }
    return out;
}

unsigned rarityColor(Rarity rarity) {
    switch (rarity) {
    case Rarity::Uncommon:
        return 0xffff55; // Vanilla §e Yellow
    case Rarity::Rare:
        return 0x55ffff; // Vanilla §b Aqua
    case Rarity::Epic:
        return 0xff55ff; // Vanilla §d Light Purple
    default:
        return 0xffffff; // Vanilla §f White
    }
}

bool visibleHud(ClientInstance& client) {
    return client.getMinecraftGame().isInGame() && !client.getOptions().getHideHud() && !client.isShowingMenu()
        && client.getTopScreenName() == "hud_screen";
}

LevelRendererPlayer const* worldRenderer(ClientInstance& client) {
    auto* renderer = client.getLevelRenderer();
    return renderer ? renderer->mLevelRendererPlayer.get() : nullptr;
}

RectangleArea rectangle(float left, float top, float right, float bottom) {
    RectangleArea area;
    area._x0 = left;
    area._y0 = top;
    area._x1 = right;
    area._y1 = bottom;
    return area;
}

void drawBeams(LevelRendererPlayer const* renderer, BaseActorRenderContext& context) {
    if (!context.mImpl) return;
    IClientInstance& client = context.mClientInstance;
    auto*            player = client.getLocalPlayer();
    if (!player) return;

    Vec3 const camera = context.mImpl->mCameraPosition;
    if (!finite(camera)) return;

    Vec3 const  playerPos    = player->getInterpolatedPosition(context.mFrameAlpha);
    auto const& playerBounds = player->getAABB();
    Vec3 const  playerFeet{playerPos.x, playerBounds.min.y, playerPos.z};
    Vec3 const  eyePos       = player->getEyePos();
    Vec3 const viewVec       = player->getViewVector(context.mFrameAlpha);
    float const viewLen      = std::sqrt(viewVec.x * viewVec.x + viewVec.y * viewVec.y + viewVec.z * viewVec.z);
    bool const  hasViewDir   = viewLen > 0.001f;
    Vec3 const  viewDir      = hasViewDir ? Vec3{viewVec.x / viewLen, viewVec.y / viewLen, viewVec.z / viewLen} : Vec3{};
    bool const  isSneaking   = player->isSneaking();
    auto const& dimension    = player->getDimension();
    int const   dimensionId  = static_cast<int>(player->getDimensionId());
    float const rangeSquared = settings.renderDistance * settings.renderDistance;

    std::vector<Beam>    beams;
    std::vector<Nametag> tags;

    for (auto* actor : player->getLevel().getRuntimeActorList()) {
        if (!actor || actor->mRemoved || !actor->isType(ActorType::ItemEntity) || !actor->mDimension->lock()
            || &actor->getDimension() != &dimension) {
            continue;
        }
        if (actor->isInvisible()) continue;

        auto const  position        = actor->getInterpolatedPosition(context.mFrameAlpha);
        auto const  delta           = position - camera;
        float const distanceSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
        if (!(distanceSquared < rangeSquared)) continue;

        auto const& stack = static_cast<ItemActor const&>(*actor).item();
        auto const* item  = stack.mItem.get();
        if (!item || stack.isNull()) continue;

        Rarity const rarity = item->getRarity(stack);
        if (rarity == Rarity::Common && !settings.showCommon) continue;

        unsigned rgb = rarityColor(rarity);
        if (settings.useCustomNameColor) {
            if (auto color = customNameColor(stack.getCustomName())) rgb = *color;
        }

        Vec3 const  playerDelta  = position - playerFeet;
        float const playerDistSq = playerDelta.x * playerDelta.x + playerDelta.y * playerDelta.y + playerDelta.z * playerDelta.z;
        float const playerDist   = std::sqrt(playerDistSq);

        // Collect nametag candidates independently of close-range beam fadeout.
        if (settings.renderNametags) {
            bool showTag = isSneaking;
            if (!showTag && settings.renderNametagsOnLook && hasViewDir) {
                Vec3 const  diff{position.x - eyePos.x, (position.y + 0.25f) - eyePos.y, position.z - eyePos.z};
                float const len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
                if (len > 0.001f) {
                    float const dot = (viewDir.x * diff.x + viewDir.y * diff.y + viewDir.z * diff.z) / len;
                    showTag         = dot > 1.0f - (settings.nametagLookSensitivity / len);
                }
            }
            if (showTag && tags.size() < kMaxNametags) {
                std::string name = stack.getHoverName();
                if (name.empty()) name = stack.getName();
                name = stripFormatting(name);
                if (!name.empty()) {
                    if (settings.renderStackCount && stack.mCount > 1) {
                        name += " x" + std::to_string(static_cast<int>(stack.mCount));
                    }
                    float const tagLift = std::min(1.0f, playerDistSq * 0.025f) + settings.nametagYOffset;
                    tags.push_back({Vec3{position.x, position.y + tagLift, position.z}, std::move(name), rgb});
                }
            }
        }

        // Smooth close-range fadeout using player feet distance (fade from 2.4 -> 1.1 blocks).
        float alpha = settings.beamAlpha;
        if (settings.fadeNearPlayer) {
            constexpr float fadeStart = 2.4f;
            constexpr float fadeEnd   = 1.1f;
            if (playerDist <= fadeEnd) continue;
            if (playerDist < fadeStart) {
                float const t = (playerDist - fadeEnd) / (fadeStart - fadeEnd);
                alpha *= t * t;
            }
        }
        // Gentle far-distance fade near the outer edge of renderDistance.
        float const camDist = std::sqrt(distanceSquared);
        float const farFade = std::clamp((1.0f - camDist / settings.renderDistance) * 5.0f, 0.0f, 1.0f);
        alpha *= farFade;
        if (alpha <= 0.04f) continue;

        beams.push_back({delta, distanceSquared, rgb, alpha});
    }

    // Publish nametag snapshot synced with this render pass camera.
    {
        std::lock_guard lock(overlayMutex);
        if (waitingCamera && waitingCamera->renderer == renderer) {
            auto cam = std::exchange(waitingCamera, std::nullopt);
            if (Clock::now() - cam->captured <= kSnapshotLifetime && settings.renderNametags && !tags.empty()) {
                cam->position   = camera;
                nametagSnapshot = std::make_shared<NametagSnapshot>(
                    NametagSnapshot{&player->getLevel(), dimensionId, Clock::now(), *cam, std::move(tags)}
                );
            } else {
                nametagSnapshot.reset();
            }
        } else if (!settings.renderNametags || tags.empty()) {
            nametagSnapshot.reset();
        }
    }

    if (beams.empty() || settings.beamAlpha <= 0.0f) return;

    auto const nearer = [](Beam const& a, Beam const& b) { return a.distanceSquared < b.distanceSquared; };
    if (beams.size() > kMaxBeams) {
        std::nth_element(beams.begin(), beams.begin() + kMaxBeams, beams.end(), nearer);
        beams.resize(kMaxBeams);
    }
    // Alpha-blended beams composite from far to near.
    std::sort(beams.rbegin(), beams.rend(), nearer);

    // Upstream rotation: 2.25 deg/tick (45 deg/sec) - 45 deg.
    float const elapsedSec = std::chrono::duration<float>(Clock::now() - startTime).count();
    float const angle      = std::fmod(elapsedSec * (kPi * 0.25f), 2.0f * kPi) - (kPi * 0.25f);
    float const cosA       = std::cos(angle);
    float const sinA       = std::sin(angle);

    // Smooth 8-stop vertical fade (silky bottom rise + bright middle + soft top tail).
    constexpr std::array<float, 8> vFrac{0.02f, 0.12f, 0.26f, 0.42f, 0.58f, 0.74f, 0.88f, 1.00f};
    constexpr std::array<float, 8> vAlpha{0.00f, 0.42f, 0.88f, 1.00f, 0.86f, 0.52f, 0.18f, 0.00f};
    constexpr std::array<float, 8> coreFrac{0.05f, 0.15f, 0.28f, 0.42f, 0.55f, 0.68f, 0.80f, 0.90f};
    constexpr std::array<float, 8> coreAlpha{0.00f, 0.48f, 0.92f, 1.00f, 0.82f, 0.45f, 0.14f, 0.00f};

    constexpr std::array<float, 5> haloX{-1.0f, -0.52f, 0.0f, 0.52f, 1.0f};
    constexpr std::array<float, 5> haloSideAlpha{0.0f, 0.34f, 1.0f, 0.34f, 0.0f};
    constexpr std::array<float, 3> coreX{-1.0f, 0.0f, 1.0f};
    constexpr std::array<float, 3> coreSideAlpha{0.0f, 1.0f, 0.0f};

    float const prismRadius = 0.048f * settings.beamRadius;
    float const haloRadius  = 0.135f * settings.beamRadius;
    float const coreRadius  = 0.040f * settings.beamRadius;
    float const totalHeight = 2.0f * settings.beamHeight;

    // Precompute rotated inner square prism corners (upstream beacon-style beam).
    std::array<std::pair<float, float>, 4> const innerCorners{
        std::pair{-sinA * prismRadius,  cosA * prismRadius},
        std::pair{ cosA * prismRadius,  sinA * prismRadius},
        std::pair{ sinA * prismRadius, -cosA * prismRadius},
        std::pair{-cosA * prismRadius, -sinA * prismRadius},
    };

    ScreenContext& screen = context.mScreenContext;
    Tessellator&   shared = screen.tessellator;

    auto render = [&](mce::MaterialPtr const& material, bool culled) {
        if (!material.mRenderMaterialInfoPtr) return false;
        Tessellator        batch(shared.mBufferResourceService);
        constexpr unsigned quadsPerBeam = static_cast<unsigned>(
            (haloX.size() - 1) * (vFrac.size() - 1)
            + 4 * (vFrac.size() - 1)
            + (coreX.size() - 1) * (coreFrac.size() - 1)
        );
        auto const vertexCount = static_cast<unsigned>(beams.size()) * quadsPerBeam * 4u * (culled ? 2u : 1u);
        batch.begin({}, mce::PrimitiveMode::QuadList, static_cast<int>(vertexCount), false);

        unsigned emittedVertices = 0;
        auto emitQuad = [&](auto const& v0, auto const& v1, auto const& v2, auto const& v3) {
            v0();
            v1();
            v2();
            v3();
            emittedVertices += 4;
            if (culled) {
                v3();
                v2();
                v1();
                v0();
                emittedVertices += 4;
            }
        };

        auto mixWhite = [](float c, float amount) { return c + (1.0f - c) * amount; };

        for (auto const& beam : beams) {
            auto const& pos   = beam.offset;
            float const red   = static_cast<float>((beam.rgb >> 16) & 255) / 255.0f;
            float const green = static_cast<float>((beam.rgb >> 8) & 255) / 255.0f;
            float const blue  = static_cast<float>(beam.rgb & 255) / 255.0f;

            float const flatDistance = std::hypot(pos.x, pos.z);
            float const rightX       = flatDistance > 0.001f ? pos.z / flatDistance : 1.0f;
            float const rightZ       = flatDistance > 0.001f ? -pos.x / flatDistance : 0.0f;

            auto emitBillboard = [&](float radius,
                                     float whiteMix,
                                     float gain,
                                     auto const& xs,
                                     auto const& xAlphas,
                                     auto const& ys,
                                     auto const& yAlphas) {
                float const r = mixWhite(red, whiteMix);
                float const g = mixWhite(green, whiteMix);
                float const b = mixWhite(blue, whiteMix);
                auto vertex = [&](std::size_t x, std::size_t y) {
                    float const side = xs[x] * radius;
                    float const py   = pos.y + settings.beamYOffset + ys[y] * totalHeight;
                    float const a    = std::clamp(beam.alpha * gain * xAlphas[x] * yAlphas[y], 0.0f, 1.0f);
                    batch.color(r, g, b, a);
                    batch.vertex(pos.x + rightX * side, py, pos.z + rightZ * side);
                };
                for (std::size_t y = 0; y + 1 < ys.size(); ++y) {
                    for (std::size_t x = 0; x + 1 < xs.size(); ++x) {
                        emitQuad(
                            [&] { vertex(x, y); },
                            [&] { vertex(x + 1, y); },
                            [&] { vertex(x + 1, y + 1); },
                            [&] { vertex(x, y + 1); }
                        );
                    }
                }
            };

            // 1. Soft outer halo (fades to 0 at left/right edges for a smooth glow).
            emitBillboard(haloRadius, 0.00f, culled ? 0.36f : 0.45f, haloX, haloSideAlpha, vFrac, vAlpha);

            // 2. Upstream-style rotating slender square prism.
            float const prismR     = mixWhite(red, 0.25f);
            float const prismG     = mixWhite(green, 0.25f);
            float const prismB     = mixWhite(blue, 0.25f);
            float const prismAlpha = beam.alpha * (culled ? 0.48f : 0.60f);
            for (std::size_t s = 0; s < 4; ++s) {
                auto const [x0, z0] = innerCorners[s];
                auto const [x1, z1] = innerCorners[(s + 1) % 4];
                for (std::size_t y = 0; y + 1 < vFrac.size(); ++y) {
                    float const y0 = pos.y + settings.beamYOffset + vFrac[y] * totalHeight;
                    float const y1 = pos.y + settings.beamYOffset + vFrac[y + 1] * totalHeight;
                    float const a0 = std::clamp(prismAlpha * vAlpha[y], 0.0f, 1.0f);
                    float const a1 = std::clamp(prismAlpha * vAlpha[y + 1], 0.0f, 1.0f);
                    emitQuad(
                        [&] { batch.color(prismR, prismG, prismB, a0); batch.vertex(pos.x + x0, y0, pos.z + z0); },
                        [&] { batch.color(prismR, prismG, prismB, a0); batch.vertex(pos.x + x1, y0, pos.z + z1); },
                        [&] { batch.color(prismR, prismG, prismB, a1); batch.vertex(pos.x + x1, y1, pos.z + z1); },
                        [&] { batch.color(prismR, prismG, prismB, a1); batch.vertex(pos.x + x0, y1, pos.z + z0); }
                    );
                }
            }

            // 3. Incandescent bright white-tinted inner core.
            emitBillboard(coreRadius, 0.78f, culled ? 0.85f : 0.95f, coreX, coreSideAlpha, coreFrac, coreAlpha);
        }

        auto mesh = batch.end(Tessellator::UploadMode::Buffered, "LootBeams", SupplementaryFieldAutoGenerationMode{});
        if (!mesh.isValid()) return false;
        mesh.renderMesh(
            screen,
            material,
            gsl::span<mce::ClientTexture const*>{},
            0,
            emittedVertices,
            OffscreenCaptureDescription{},
            nullptr
        );
        return true;
    };

    if (client.getOptions().getGraphicsMode() == GraphicsMode::Fancy) {
        mce::MaterialPtr hologram(mce::RenderMaterialGroup::switchable(), HashedString{"holo_hand_pointer"});
        if (render(hologram, true)) return;
    }
    mce::MaterialPtr lightning(mce::RenderMaterialGroup::common(), HashedString{"lightning"});
    render(lightning, false);
}

void drawNametags(AfterUIRenderEvent& event) {
    if (!settings.renderNametags || event.screenView().getScreenName() != "hud_screen") return;
    auto  client = ll::service::getClientInstance();
    auto* player = client ? client->getLocalPlayer() : nullptr;
    if (!player || !visibleHud(*client)) return;

    std::shared_ptr<NametagSnapshot const> snapshot;
    {
        std::lock_guard lock(overlayMutex);
        snapshot = nametagSnapshot;
    }
    auto const now = Clock::now();
    if (!snapshot || snapshot->tags.empty() || snapshot->camera.renderer != worldRenderer(*client)
        || snapshot->level != &player->getLevel()
        || snapshot->dimension != static_cast<int>(player->getDimensionId())
        || now - snapshot->captured > kSnapshotLifetime) {
        return;
    }

    auto&       ctx    = event.uiRenderContext();
    auto const  clip   = ctx.getFullClippingRectangle();
    float const left   = clip._x0, top = clip._y0, right = clip._x1, bottom = clip._y1;
    float const width  = right - left, height = bottom - top;
    if (!(width > 0.0f && height > 0.0f)) return;

    struct ProjectedTag {
        Nametag const* tag;
        float          x, y, depth;
    };
    std::vector<ProjectedTag> projected;
    projected.reserve(snapshot->tags.size());
    auto const& cam = snapshot->camera;
    for (auto const& tag : snapshot->tags) {
        Vec3 const      rel = tag.anchor - cam.position;
        glm::vec3 const offset{rel.x, rel.y, rel.z};
        float const     depth = glm::dot(offset, cam.forward);
        if (!(depth > 0.10f) || glm::dot(offset, offset) > settings.renderDistance * settings.renderDistance) continue;
        float const x = glm::dot(offset, cam.right) * cam.horizontalScale / depth;
        float const y = glm::dot(offset, cam.up) * cam.verticalScale / depth;
        if (!(std::abs(x) < 1.0f && std::abs(y) < 1.0f)) continue;
        projected.push_back({&tag, left + (1.0f + x) * width * 0.5f, top + (1.0f - y) * height * 0.5f, depth});
    }
    if (projected.empty()) return;

    // Draw far to near.
    std::sort(projected.begin(), projected.end(), [](auto const& a, auto const& b) { return a.depth > b.depth; });

    auto        fontHandle = client->getFontHandle();
    auto const& font       = fontHandle.mDefaultFont.get();
    bool        drew       = false;

    for (auto const& item : projected) {
        auto const& tag   = *item.tag;
        float const scale = std::clamp(
            height * cam.verticalScale * 0.018f * settings.nametagScale / item.depth,
            0.60f * settings.nametagScale,
            0.95f * settings.nametagScale
        );
        float const textWidth = font ? static_cast<float>(ctx.getLineLength(*font, tag.text, scale, false))
                                     : static_cast<float>(tag.text.size()) * 6.0f * scale;
        float const padX      = 3.5f * scale;
        float const boxHeight = 11.5f * scale;
        float const halfWidth = textWidth * 0.5f + padX;
        float const x0        = item.x - halfWidth;
        float const x1        = item.x + halfWidth;
        float const y0        = item.y - boxHeight;
        float const y1        = item.y;
        if (x0 < left || x1 > right || y0 < top || y1 > bottom) continue;

        float const r = static_cast<float>((tag.rgb >> 16) & 255) / 255.0f;
        float const g = static_cast<float>((tag.rgb >> 8) & 255) / 255.0f;
        float const b = static_cast<float>(tag.rgb & 255) / 255.0f;

        // Translucent dark plate with subtle rarity-colored border.
        mce::Color const borderColor{r, g, b, 1.0f};
        float const      border = std::max(0.75f, 0.8f * scale);
        ctx.fillRectangle(rectangle(x0 - border, y0 - border, x1 + border, y1 + border), borderColor, 0.35f);
        ctx.fillRectangle(rectangle(x0, y0, x1, y1), mce::Color(10, 12, 16), 0.58f);

        auto const            textRect = rectangle(x0, y0 + 1.0f * scale, x1, y1);
        TextMeasureData const textData{scale, 0, true, false, false, ui::TextAlignment::Center};
        CaretMeasureData const caretData{0, false};
        mce::Color const      textColor{r, g, b, 1.0f};
        if (font) {
            ctx.drawText(*font, textRect, std::string_view(tag.text), textColor, 1.0f, ui::TextAlignment::Center, textData, caretData);
        } else {
            ctx.drawDebugText(textRect, std::string(tag.text), textColor, 1.0f, ui::TextAlignment::Center, textData, caretData);
        }
        drew = true;
    }
    if (drew) ctx.flushText(0.016f, std::nullopt);
}

LL_TYPE_INSTANCE_HOOK(
    CaptureCamera,
    ll::memory::HookPriority::Highest,
    LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera,
    void,
    mce::Camera& camera,
    float        alpha
) {
    origin(camera, alpha);
    if (!active.load()) return;
    try {
        std::lock_guard lock(overlayMutex);
        waitingCamera.reset();
        if (camera.viewMatrixStack->stack->empty() || camera.projectionMatrixStack->stack->empty()) return;

        auto const& view       = *camera.viewMatrixStack->top()._m;
        auto const& projection = *camera.projectionMatrixStack->top()._m;
        float const x          = projection[0][0];
        float const y          = projection[1][1];
        if (!std::isfinite(x) || !std::isfinite(y) || x <= 0.0f || y <= 0.0f
            || !(std::abs(projection[2][3] + 1.0f) < 0.001f && std::abs(projection[3][3]) < 0.001f
                 && std::abs(projection[2][0]) < 0.001f && std::abs(projection[2][1]) < 0.001f)) {
            return;
        }

        waitingCamera = CameraFrame{
            this,
            Clock::now(),
            { view[0][0],  view[1][0],  view[2][0]},
            { view[0][1],  view[1][1],  view[2][1]},
            {-view[0][2], -view[1][2], -view[2][2]},
            x,
            y,
            {}
        };
    } catch (...) {
        // Never let camera capture disturb the game render pipeline.
    }
}

LL_TYPE_INSTANCE_HOOK(
    RenderLootBeams,
    ll::memory::HookPriority::Normal,
    LevelRendererPlayer,
    &LevelRendererPlayer::$renderEntityEffects,
    void,
    BaseActorRenderContext& context
) {
    origin(context);
    if (!active.load()) return;
    try {
        drawBeams(this, context);
    } catch (std::exception const& error) {
        if (!renderErrorLogged.exchange(true)) {
            ll::mod::NativeMod::current()->getLogger().error("LootBeams rendering failed: {}", error.what());
        }
    } catch (...) {
        if (!renderErrorLogged.exchange(true)) {
            ll::mod::NativeMod::current()->getLogger().error("LootBeams rendering failed: unknown exception");
        }
    }
}

} // namespace

struct Mod {
    std::weak_ptr<ll::mod::NativeMod> self;
    ll::event::ListenerPtr            uiListener;
    bool                              cameraHooked = false;
    bool                              renderHooked = false;

    bool load() {
        auto mod = ll::mod::NativeMod::current();
        self     = mod;
        auto const path = mod->getConfigDir() / "config.json";
        try {
            std::filesystem::create_directories(path.parent_path());
            Config loaded;
            auto   updater = [](Config& cfg, nlohmann::ordered_json& data) {
                int const oldVersion = data.contains("version") && data["version"].is_number_integer()
                                         ? data["version"].get<int>()
                                         : 0;
                if (oldVersion < 2) {
                    // Migrate from v1 tapered billboard settings to v2 upstream-style settings.
                    data.erase("beamHeight");
                    data.erase("beamWidth");
                    data.erase("opacity");
                }
                return ll::config::defaultConfigUpdater(cfg, data);
            };
            bool const upToDate = ll::config::loadConfig(loaded, path, updater);
            loaded.renderDistance         = std::clamp(loaded.renderDistance, 4.0f, 96.0f);
            loaded.beamRadius             = std::clamp(loaded.beamRadius, 0.1f, 5.0f);
            loaded.beamHeight             = std::clamp(loaded.beamHeight, 0.2f, 10.0f);
            loaded.beamYOffset            = std::clamp(loaded.beamYOffset, -4.0f, 8.0f);
            loaded.beamAlpha              = std::clamp(loaded.beamAlpha, 0.0f, 1.0f);
            loaded.nametagLookSensitivity = std::clamp(loaded.nametagLookSensitivity, 0.002f, 0.5f);
            loaded.nametagScale           = std::clamp(loaded.nametagScale, 0.4f, 2.5f);
            loaded.nametagYOffset         = std::clamp(loaded.nametagYOffset, -2.0f, 4.0f);
            settings                      = loaded;
            if (!upToDate) {
                ll::config::saveConfig(settings, path);
            }
        } catch (std::exception const& error) {
            mod->getLogger().warn("LootBeams is using default settings: {}", error.what());
        }
        return true;
    }

    bool enable() {
        if (!settings.enabled) return true;
        auto mod = self.lock();
        if (!mod) return false;
        cameraHooked = CaptureCamera::hook() == 0;
        renderHooked = cameraHooked && RenderLootBeams::hook() == 0;
        if (!renderHooked) {
            mod->getLogger().error("Could not hook the LootBeams renderers");
            disable();
            return false;
        }
        auto& bus  = ll::event::EventBus::getInstance();
        uiListener = bus.emplaceListener<AfterUIRenderEvent>(
            [](AfterUIRenderEvent& event) {
                if (!active.load()) return;
                try {
                    drawNametags(event);
                } catch (...) {
                    // Keep vanilla HUD intact if overlay rendering fails.
                }
            },
            ll::event::EventPriority::Normal,
            self
        );
        if (!uiListener) {
            mod->getLogger().error("Could not register LootBeams UI listener");
            disable();
            return false;
        }
        renderErrorLogged = false;
        active.store(true);
        mod->getLogger().info("LootBeams enabled");
        return true;
    }

    bool disable() {
        active.store(false);
        if (uiListener) {
            ll::event::EventBus::getInstance().removeListener<AfterUIRenderEvent>(std::exchange(uiListener, {}));
        }
        if (renderHooked) RenderLootBeams::unhook();
        if (cameraHooked) CaptureCamera::unhook();
        renderHooked = cameraHooked = false;
        std::lock_guard lock(overlayMutex);
        waitingCamera.reset();
        nametagSnapshot.reset();
        return true;
    }
};

Mod entry;
} // namespace lootbeams

LL_REGISTER_MOD(lootbeams::Mod, lootbeams::entry)
