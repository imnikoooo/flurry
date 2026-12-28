#ifndef CHROME_BROWSER_UI_WEBUI_FLURRY_ABOUT_UI_H_
#define CHROME_BROWSER_UI_WEBUI_FLURRY_ABOUT_UI_H_

#include "content/public/browser/web_ui_controller.h"
#include "content/public/browser/webui_config.h"

class FlurryAboutUI;

class FlurryAboutUIConfig
    : public content::DefaultWebUIConfig<FlurryAboutUI> {
 public:
  FlurryAboutUIConfig() : DefaultWebUIConfig("chrome", "flurry-about") {}
};

class FlurryAboutUI : public content::WebUIController {
 public:
  explicit FlurryAboutUI(content::WebUI* web_ui);
  FlurryAboutUI(const FlurryAboutUI&) = delete;
  FlurryAboutUI& operator=(const FlurryAboutUI&) = delete;
  ~FlurryAboutUI() override;
};

#endif  // CHROME_BROWSER_UI_WEBUI_FLURRY_ABOUT_UI_H_
