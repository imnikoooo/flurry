#ifndef CHROME_BROWSER_UI_WEBUI_FLURRY_SETUP_UI_H_
#define CHROME_BROWSER_UI_WEBUI_FLURRY_SETUP_UI_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

class FlurrySetupUI;

class FlurrySetupUIConfig
    : public content::DefaultWebUIConfig<FlurrySetupUI> {
 public:
  FlurrySetupUIConfig() : DefaultWebUIConfig("chrome", "flurry-setup") {}
};

class FlurrySetupUI : public content::WebUIController {
 public:
  explicit FlurrySetupUI(content::WebUI* web_ui);
  FlurrySetupUI(const FlurrySetupUI&) = delete;
  FlurrySetupUI& operator=(const FlurrySetupUI&) = delete;
  ~FlurrySetupUI() override;
};

#endif  // CHROME_BROWSER_UI_WEBUI_FLURRY_SETUP_UI_H_
