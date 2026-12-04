# Native distribution dependencies

The editor retains the licenses of its npm dependencies. Webpack emits extracted
license comments beside the JavaScript bundles; distribute these files with the editor.

- Microsoft WebView2 SDK 1.0.3537.50: Microsoft license, included in `licenses/WebView2-SDK.txt`.
  https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.3537.50
- Microsoft WebView2 Runtime: redistributed using Microsoft's signed Evergreen
  installer and governed by its own license. The application does not uninstall the
  shared runtime.
  https://developer.microsoft.com/microsoft-edge/webview2/
- nlohmann/json 3.11.3: MIT license (below).
  https://github.com/nlohmann/json/tree/v3.11.3

Copyright (c) 2013-2023 Niels Lohmann

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
