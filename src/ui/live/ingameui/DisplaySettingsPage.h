// license:GPLv3+

#pragma once

#include "EmbeddedFit.h"
#include "InGameUIPage.h"

#include "plugins/VPXPlugin.h"

namespace VPX::InGameUI
{

class DisplayHomePage final : public InGameUIPage
{
public:
   DisplayHomePage();

private:
   void BuildPage() override;
};


class DisplaySettingsPage final : public InGameUIPage
{
public:
   explicit DisplaySettingsPage(VPXWindowId wndId);
   void Close(bool isBackwardAnimation) override;
   void Update(float elapsedS) override;

   void ResetToStoredValues() override;
   void ResetToDefaults() override;
   // Rails of the table in a table silhouette, once the embedded outputs (which the capture may hold) are blanked out
   static std::optional<EmbeddedFit::Rails> FindRailsBesideTable(Player& player, vector<uint8_t>& rgba, int width, int height);

private:
   void ResetARLock();
   bool IsSeenRotated();   // Embedded output on a quarter turned playfield: width and height are swapped as seen by the player
   int2 GetLockedAspect(); // Locked aspect ratio in output pixels (the lock is chosen as seen by the player)
   void StartFitToContent(bool enabled);
   void FitToContent();
   void BuildPage() override;
   void BuildWindowPage();
   void BuildEmbeddedPage();
   VPX::RenderOutput& GetOutput(VPXWindowId wndId);
   VPX::Window* GetWindow();

   void OnStaticRenderDirty();
   bool m_staticPrepassDisabled = false;

   const VPXWindowId m_wndId;
   const bool m_isMainWindow;
   vector<Window::DisplayConfig> m_displays;
   vector<string> m_displayNames;
   int m_arLock = 0;
   bool m_fitToContent = false; // Output just enabled: fit it to the content once its renderer has drawn
   unsigned int m_delayApplyNotifId = 0;

   // Fit beside table (embedded Backglass and ScoreView)
   void BuildFitBesideTableSection();
   void StartFitBesideTable();
   void FitBesideTable(vector<uint8_t>& rgba, int width, int height);
   int m_fitCorner = 0;
   int m_fitMargin = 0;
   bool m_fitPending = false; // Waiting for the table silhouette
   unsigned int m_fitNotifId = 0;
};

}
