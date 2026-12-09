import * as React from "react";
import { createRoot } from "react-dom/client";
import App from "./components/App";
import { FluentProvider, webDarkTheme, webLightTheme } from "@fluentui/react-components";
import { isSystemDark, subscribeSystemThemeChange } from "./utils/systemTheme";
import { waitForNativeReady } from "./hosts/nativeRuntime";
import { markStartup } from "./utils/startupPerformance";
import { isNativeHost } from "./hosts/nativeBridge";

/* global document, module, require */

markStartup("app-entry");

const rootElement = document.getElementById("container");
const root = rootElement ? createRoot(rootElement) : undefined;

const RootApp = ({ AppComponent }) => {
  const [isDark, setIsDark] = React.useState(isSystemDark);
  const [officeStatus, setOfficeStatus] = React.useState("connecting");
  const [officeFormats, setOfficeFormats] = React.useState(["png"]);
  const [recoveredDraft, setRecoveredDraft] = React.useState(null);

  React.useLayoutEffect(() => {
    markStartup("app-visible");
  }, []);

  React.useEffect(() => {
    let active = true;
    const initializeOffice = async () => {
      try {
        const info = await waitForNativeReady();
        markStartup("office-ready");
        if (active) {
          setOfficeFormats(info.formats);
          setRecoveredDraft(info.draft ?? null);
          setOfficeStatus("ready");
        }
      } catch {
        if (active) {
          setOfficeStatus("error");
        }
      }
    };
    if (isNativeHost()) initializeOffice();
    else setOfficeStatus("unavailable");
    return () => {
      active = false;
    };
  }, []);

  React.useEffect(() => {
    setIsDark(isSystemDark());
    return subscribeSystemThemeChange(() => setIsDark(isSystemDark()));
  }, [officeStatus]);

  return (
    <FluentProvider theme={isDark ? webDarkTheme : webLightTheme}>
      <AppComponent
        officeStatus={officeStatus}
        officeFormats={officeFormats}
        recoveredDraft={recoveredDraft}
      />
    </FluentProvider>
  );
};

// Render the editor immediately; document actions wait for the native handshake.
root?.render(<RootApp AppComponent={App} />);

if (module.hot) {
  module.hot.accept("./components/App", () => {
    const NextApp = require("./components/App").default;
    root?.render(<RootApp AppComponent={NextApp} />);
  });
}
