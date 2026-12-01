// license:GPLv3+

// Personal batch tool (not for upstream): plays one table, fits its embedded Backglass and ScoreView beside the table rails
// (same fit as the "Fit beside table" action of the display settings pages), logs one machine readable result line and exits.
#include "core/stdafx.h"
#include "AppCommands.h"

#include "core/TableCatalog.h"
#include "parts/pintable.h"
#include "renderer/Renderer.h"
#include "ui/LoadProgress.h"
#include "ui/live/ingameui/DisplaySettingsPage.h"
#include "ui/live/ingameui/EmbeddedFit.h"

#include <nlohmann/json.hpp>

namespace
{
using VPX::InGameUI::DisplaySettingsPage;
using namespace VPX::InGameUI::EmbeddedFit;

constexpr double kContentTimeoutS = 20.; // Embedded window with nothing rendered into it after this: skipped-no-content
constexpr double kWarmupS = 2.; // Table shown for at least this long before capturing it
constexpr double kSilhouetteTimeoutS = 15.; // Table silhouette not delivered after this: timeout

struct FitWindow
{
   VPXWindowId id;
   const char* name;
   string status; // Empty while pending
   string reason;
   bool embedded = false;
   bool seenContent = false;
   bool hasCurrent = false;
   Rect current;
   std::optional<Rect> proposed;
   int aspectW = 16, aspectH = 9;
   int corner = 0;
};

class FitEmbeddedRun
{
public:
   FitEmbeddedRun(const std::filesystem::path& tablePath, bool dryRun)
      : m_tablePath(tablePath)
      , m_dryRun(dryRun)
   {
   }

   // Decides what can be known without playing the table. Returns true when the result is complete
   bool InitFromTable(PinTable* table)
   {
      const Settings& settings = table->GetSettings();
      m_margin = settings.GetPlayer_EmbeddedFitMargin();
      TableCatalog::Entry entry;
      entry.tablePath = m_tablePath;
      entry.infoPath = table->GetCompanionFileName(".info"s);
      if (!entry.infoPath.empty() && FileExists(entry.infoPath))
      {
         TableCatalog::ReadInfoFile(entry);
         m_year = entry.info.year;
      }
      for (FitWindow& w : m_windows)
      {
         w.embedded = settings.GetWindow_Mode(w.id) == VPX::RenderOutput::OM_EMBEDDED;
         w.corner = w.id == VPXWINDOW_ScoreView ? settings.GetScoreView_ScoreViewFitCorner() : settings.GetBackglass_BackglassFitCorner();
         // ScoreView is always 16:9, Backglass is 4:3 for tables before 1980
         w.aspectW = (w.id == VPXWINDOW_Backglass && m_year > 0 && m_year < 1980) ? 4 : 16;
         w.aspectH = (w.id == VPXWINDOW_Backglass && m_year > 0 && m_year < 1980) ? 3 : 9;
         if (!w.embedded)
            w.status = "skipped-not-embedded";
         else if (m_year <= 0)
         {
            w.status = "no-year";
            w.reason = entry.infoPath.empty() || !FileExists(entry.infoPath) ? "no .info file" : "no Info.Year in the .info file";
            // Stored rect, the player's clamping to the playfield window is not applied
            w.hasCurrent = true;
            w.current = { settings.GetWindow_WndX(w.id), settings.GetWindow_WndY(w.id), settings.GetWindow_Width(w.id), settings.GetWindow_Height(w.id) };
         }
      }
      return IsComplete();
   }

   bool IsComplete() const
   {
      return std::ranges::none_of(m_windows, [](const FitWindow& w) { return w.status.empty(); });
   }

   bool IsEmitted() const { return m_emitted; }

   void Step(Player& player)
   {
      if (m_emitted)
         return;
      const uint64_t now = SDL_GetTicksNS();
      if (!m_started)
      {
         m_started = true;
         m_startNS = now;
         for (FitWindow& w : m_windows)
            if (w.status.empty())
            {
               const VPX::RenderOutput& output = GetOutput(player, w.id);
               int x, y;
               output.GetPos(x, y);
               w.hasCurrent = true;
               w.current = { x, y, output.GetWidth(), output.GetHeight() };
            }
      }
      const double elapsed = static_cast<double>(now - m_startNS) / 1e9;
      Renderer* const renderer = player.m_renderer.get();
      if (!m_requested)
      {
         bool allSeen = true;
         for (FitWindow& w : m_windows)
         {
            if (!w.status.empty())
               continue;
            // A renderer can claim the window without drawing into it (m_ancillaryWndRendered is set, e.g. a ScoreView without a matching display source):
            // the bounds of what was drawn on the last frame are only set when something was
            if (const vec4& bounds = renderer->GetAncillaryContentBounds(w.id); !w.seenContent && bounds.z > bounds.x && bounds.w > bounds.y)
            {
               w.seenContent = true;
               PLOGI << std::format("FitEmbedded: {} content after {:.2f}s, bounds {:.3f},{:.3f} {:.3f},{:.3f}", w.name, elapsed, bounds.x, bounds.y, bounds.z, bounds.w);
            }
            allSeen &= w.seenContent;
         }
         const bool timedOut = elapsed > kContentTimeoutS;
         if (!allSeen && !timedOut)
            return;
         for (FitWindow& w : m_windows)
            if (w.status.empty() && !w.seenContent)
               w.status = "skipped-no-content";
         if (IsComplete())
            return Finish(player);
         if (elapsed < kWarmupS)
            return;
         if (!renderer->IsTableSilhouetteSupported())
         {
            SetPending("error", "table silhouette capture is not supported"s);
            return Finish(player);
         }
         renderer->RequestTableSilhouette();
         m_requested = true;
         m_requestNS = now;
         return;
      }
      if (std::optional<Renderer::TableSilhouette> silhouette = renderer->PollTableSilhouette(); silhouette)
      {
         Fit(player, *silhouette);
         return Finish(player);
      }
      if (static_cast<double>(now - m_requestNS) / 1e9 > kSilhouetteTimeoutS)
      {
         renderer->CancelTableSilhouette();
         SetPending("timeout", "table silhouette not delivered"s);
         Finish(player);
      }
   }

   void Emit()
   {
      nlohmann::ordered_json windows = nlohmann::ordered_json::object();
      for (const FitWindow& w : m_windows)
      {
         nlohmann::ordered_json j;
         j["status"] = w.status;
         if (!w.reason.empty())
            j["reason"] = w.reason;
         j["aspect"] = w.id == VPXWINDOW_Backglass && m_year <= 0 ? nlohmann::ordered_json(nullptr) : nlohmann::ordered_json(std::format("{}:{}", w.aspectW, w.aspectH));
         j["corner"] = w.corner == static_cast<int>(Corner::TopLeft) ? "TopLeft" : "TopRight";
         j["current"] = w.hasCurrent ? RectJson(w.current) : nlohmann::ordered_json(nullptr);
         j["proposed"] = w.proposed ? RectJson(*w.proposed) : nlohmann::ordered_json(nullptr);
         windows[w.name] = std::move(j);
      }
      nlohmann::ordered_json result;
      result["table"] = PathToUTF8(m_tablePath);
      result["dryRun"] = m_dryRun;
      result["year"] = m_year > 0 ? nlohmann::ordered_json(m_year) : nlohmann::ordered_json(nullptr);
      result["margin"] = m_margin;
      if (m_containerW > 0)
      {
         result["container"] = { { "w", m_containerW }, { "h", m_containerH } };
         result["rotation"] = m_rotation;
      }
      if (m_rails)
         result["rails"] = { { "left", { { "slope", m_rails->left.slope }, { "offset", m_rails->left.offset } } },
            { "right", { { "slope", m_rails->right.slope }, { "offset", m_rails->right.offset } } } };
      if (!m_savedTo.empty())
         result["savedTo"] = m_savedTo;
      result["windows"] = std::move(windows);
      PLOGI << "FITEMBEDDED_RESULT " << result.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
      m_emitted = true;
   }

   // The session ended without a result
   void EmitIfPending()
   {
      if (m_emitted)
         return;
      SetPending("error", "play session ended before the fit completed"s);
      Emit();
   }

private:
   static VPX::RenderOutput& GetOutput(Player& player, VPXWindowId id) { return id == VPXWINDOW_ScoreView ? player.m_scoreViewOutput : player.m_backglassOutput; }

   static nlohmann::ordered_json RectJson(const Rect& r) { return { { "x", r.x }, { "y", r.y }, { "w", r.w }, { "h", r.h } }; }

   void SetPending(const char* status, const string& reason)
   {
      for (FitWindow& w : m_windows)
         if (w.status.empty())
         {
            w.status = status;
            w.reason = reason;
         }
   }

   void Fit(Player& player, Renderer::TableSilhouette& silhouette)
   {
      m_containerW = player.m_playfieldWnd->GetWidth();
      m_containerH = player.m_playfieldWnd->GetHeight();
      m_rotation = player.m_renderer->GetEmbeddedOutputRotation();
      m_rails = DisplaySettingsPage::FindRailsBesideTable(player, silhouette.rgba, silhouette.width, silhouette.height);
      for (FitWindow& w : m_windows)
      {
         if (!w.status.empty())
            continue;
         if (!m_rails)
         {
            w.status = "no-edge";
            continue;
         }
         w.proposed = FitBesideRail(*m_rails, static_cast<Corner>(w.corner), static_cast<float>(w.aspectW) / static_cast<float>(w.aspectH), m_margin, m_containerW, m_containerH, m_rotation);
         w.status = w.proposed ? "fitted" : "no-room";
      }
      if (m_dryRun || std::ranges::none_of(m_windows, [](const FitWindow& w) { return w.proposed.has_value(); }))
         return;
      // Same as the display settings page saving as a table override
      Settings& tableSettings = g_settingsService.GetActiveSettings();
      for (const FitWindow& w : m_windows)
         if (w.proposed)
         {
            tableSettings.Reset(Settings::m_propWindow_Width[w.id]);
            tableSettings.Reset(Settings::m_propWindow_Height[w.id]);
            tableSettings.Reset(Settings::m_propWindow_WndX[w.id]);
            tableSettings.Reset(Settings::m_propWindow_WndY[w.id]);
            tableSettings.Set(Settings::m_propWindow_Width[w.id], w.proposed->w, true);
            tableSettings.Set(Settings::m_propWindow_Height[w.id], w.proposed->h, true);
            tableSettings.Set(Settings::m_propWindow_WndX[w.id], w.proposed->x, true);
            tableSettings.Set(Settings::m_propWindow_WndY[w.id], w.proposed->y, true);
         }
      tableSettings.Save();
      m_savedTo = PathToUTF8(player.m_ptable->GetSettingsFileName());
   }

   void Finish(Player& player)
   {
      Emit();
      player.SetCloseState(Player::CS_CLOSE_APP);
   }

   const std::filesystem::path m_tablePath;
   const bool m_dryRun;
   FitWindow m_windows[2] = { { VPXWINDOW_Backglass, "backglass" }, { VPXWINDOW_ScoreView, "scoreview" } };
   int m_year = 0;
   int m_margin = 0;
   int m_containerW = 0, m_containerH = 0, m_rotation = 0;
   std::optional<Rails> m_rails;
   string m_savedTo;
   bool m_started = false;
   bool m_requested = false;
   bool m_emitted = false;
   uint64_t m_startNS = 0;
   uint64_t m_requestNS = 0;
};
}

FitEmbeddedCommand::FitEmbeddedCommand(const std::filesystem::path& tableFilename, bool dryRun)
   : TableBasedCommand(tableFilename)
   , m_dryRun(dryRun)
{
}

void FitEmbeddedCommand::Execute()
{
   CComObject<PinTable>* table = LoadTable();
   FitEmbeddedRun run(m_tableFilename, m_dryRun);
   if (run.InitFromTable(table))
   {
      run.Emit();
      table->Release();
      return;
   }
   Player::s_ignoreWndFocus = true; // Unattended: keep playing whatever the window focus is
   ScopedUserMessageSink msgSink(nullptr); // Batch: report user messages to the log only
   LoadProgress loadProgress;
   auto player = std::make_unique<Player>(table, Player::PlayMode::Play, loadProgress);
   player->m_onLogicStep = [&run, p = player.get()]() { run.Step(*p); };
   player->GameLoop();
   if (player->m_onLogicStep)
      player->m_onLogicStep = nullptr;
   player = nullptr;
   table->Release();
   run.EmitIfPending();
}
