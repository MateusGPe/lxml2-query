# Third-Party Notices

`lxml2-query` incorporates or ports design logic and test vectors from the following open-source projects. Their respective copyright notices and license terms are reproduced below.

---

## 1. `speedata/goxpath` (BSD-3-Clause)

Used as the primary architectural reference for the AST-walking XPath 3.1 engine.

```text
Copyright 2021–2024 Patrick Gundlach, Berlin

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

---

## 2. `lestrrat-go/helium` (MIT)

Used as the secondary reference for `libxml2`-faithful DOM, axis, namespace, document-order, and XPath 3.1 type/evaluation conformance.

```text
The MIT License (MIT)

Copyright (c) 2015 lestrrat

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
```

---

## 3. `andybalholm/cascadia` (BSD-3-Clause) & `libxml2` (MIT)

- CSS selector engine semantics and test vectors are derived in part from `andybalholm/cascadia` (BSD-3-Clause).
- Underlying XML/HTML DOM parsing and tree structures are provided by `libxml2` (MIT License).

---

## 4. `lexbor/lexbor` (Apache-2.0)

- Optional WHATWG HTML5 parsing backend when built with `-DLXML2_QUERY_HTML5=ON` (`LXQ_HAS_HTML5`) is provided by `lexbor` (Apache License 2.0). When distributing binaries built with `LXML2_QUERY_HTML5=ON`, retain the `NOTICE` below per Apache-2.0 §4:

```text
   Lexbor.

   Copyright 2018-2020 Alexander Borisov

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
```

---

## 5. Summary of Build Dependency Licenses

All dependencies are permissively licensed and compatible with `lxml2-query` (MIT):

| Dependency | License | Enabled When |
| :--- | :--- | :--- |
| `libxml2` | MIT | Always |
| `utf8proc` | MIT | `LXML2_QUERY_XPATH3=ON` (default) |
| `fast_float` | Apache-2.0 / MIT / BSL-1.0 | `LXML2_QUERY_XPATH3=ON` (default) |
| `jsoncons` | Boost Software License 1.0 | `LXML2_QUERY_XPATH3=ON` (default) |
| `re2` | BSD-3-Clause | `LXML2_QUERY_XPATH3=ON` or `LXML2_QUERY_CSS_RE2=ON` |
| `lexbor` | Apache-2.0 | `LXML2_QUERY_HTML5=ON` (default `OFF`) |

> **Note on Apache-2.0:** Apache-2.0 is compatible with MIT and GPLv3, but not GPLv2-only downstream projects. Keeping `LXML2_QUERY_HTML5=OFF` by default avoids pulling Apache-2.0 into builds that do not opt in.

---

## 6. Vendored Conformance Test Suites (`tests/conformance/data/`)

`tests/conformance/data/` includes extracted test vectors and fixture documents from the following open-source conformance suites, with origin repository URLs and commit SHAs recorded in `qt3_conformance.json` and `css_conformance.json`:

- **`w3c/qt3tests`** (`https://github.com/w3c/qt3tests`) — W3C Test Suite License (filtered `XP31+` test cases in `qt3_conformance.json` and unmodified fixture XML documents in `qt3_docs/`).
- **`facelessuser/soupsieve`** (`https://github.com/facelessuser/soupsieve`) — MIT License (`css_conformance.json`).
- **`fb55/css-select`** (`https://github.com/fb55/css-select`) — BSD-2-Clause License (`css_conformance.json`).
- **`web-platform-tests/wpt` (`css/selectors/`)** (`https://github.com/web-platform-tests/wpt`) — W3C 3-Clause BSD License / W3C Test Suite License (`css_conformance.json`).
