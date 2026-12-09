# FERF-01 — OG 1.10.163 / AE 1.11.240 Binary Audit

Evidence level: **VERIFIED_STATIC** unless a row says otherwise. All RVAs are
image-relative and are not portable between runtimes.

## 1. Binary identity

| Runtime | File | SHA-256 | Size | Version resource |
|---|---|---|---:|---|
| OG 1.10.163 | `projects/DualWieldFramework/build/ghidra/input/Fallout4-1.10.163.exe` | `de0d932e3d66d61619c36a2f47678964e1ab7ee4840e7be57b37c0f15c0d5bd1` | 65,503,104 | `1.10.163.0` |
| OG alternate | `vendor/ghidra/inputs/f4/og/Fallout4.exe.unpacked.exe` | `c53500f71ae7e9151183a67010d7959831fa48d75327b8c7a2e825ce4ec382dd` | 65,503,232 | `1.10.163.0` |
| AE 1.11.240 | `D:/UserData/Downloads/Fallout4 (1).exe` | `061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e` | 55,343,016 | `1.11.240.0` |
| AE duplicate | `vendor/ghidra/inputs/f4/240/Fallout4.exe` | `061c1ab3738612dbc46d748f02c27795a1003501c90c15d1e649d8a07fcbbb4e` | 55,343,016 | `1.11.240.0` |

Both files have PE32+ AMD64 headers and image base `0x140000000`.

### 1.1 OG equivalence

The Owner-recorded OG hash is reproducible. The two OG files have identical
`.interpr`, `.rdata`, `.data`, `.pdata`, `.tls`, `.rsrc`, `.reloc`, and `.bind`
section bytes. Only two bytes in `.text` differ, at file offsets `0x1480ABB`
and `0x1480B7B`. None of the audited RVAs are affected. The unpacked copy can
therefore be used as a cross-check, while the recorded `de0d932…` file remains
the primary identity.

### 1.2 AE hash discrepancy

The task's historical AE SHA-256, `fdcef37ac1230af6d0b0050eb2142b139ef3a867b37b9211fb6edfcc646072f8`,
does not match either local AE copy. Two independent copies agree on
`061c1ab3…`. The historical value is marked **HISTORICAL / NOT REPRODUCED**;
the actual file evidence wins.

The Owner-supplied `D:/UserData/Downloads/Fallout4.exe` is **not** OG 1.10.163.
It is `1.10.984.0` with SHA-256 `6c54e615…`. It was excluded from the FERF
runtime matrix.

## 2. Core function inventory

### 2.1 OG 1.10.163

| Function | RVA | Key evidence |
|---|---:|---|
| Animation ApplyMorphs | `0x683C90` | 16-byte prologue `48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57`; calls accessors at `0x683D3F` / `0x683D5F`; calls Geometry Evaluator at `0x683DFB`; `ret` at `0x683E34` |
| Batch wrapper | `0x685C80` | `sub rsp, 0x1F0`; index buffer `rsp+0x30`; weight buffer `rsp+0x110`; channel loop bound `0x36` |
| Batch CALL | `0x685E0E` | `E8 7D DE FF FF` → `0x683C90` |
| Single wrapper | `0x685E30` | one-element arrays; call at `0x685EA2` |
| Single CALL | `0x685EA2` | `E8 E9 DD FF FF` → `0x683C90` |
| Named Apply | `0x683BE0` | calls Named Lookup `0x684010` at `0x683C1B`; FOD Evaluator at `0x683C46`; Geometry Evaluator at `0x683C5A`; returns `bool` |
| Named Lookup | `0x684010` | index byte table `+0x10`, bytes `+0x98`, count `+0xA0`; `0xB0` / `0xFF` branches |
| Geometry Evaluator | `0x682290` | 5-argument ABI; lock helper at `0x141BC3460`; dynamic vertices `+0x180` |
| FOD Evaluator | `0x682580` | weight range `[-1.0, 1.0]`; DIFF type check at `record+0x8 == 0` |
| DIFF Evaluator | `0x682A90` | scale `+0x28`, base/packed count `+0x2C`, model vertex count `+0x30`, run count `+0x34`, data pointer `+0x10` |
| Primary Accessor | `0x29347A0` | count `+0x10`, array `+0x0`, stride `0x38` |
| Secondary Accessor | `0x2934A70` | count `+0x28`, array `+0x18`, stride `0x30` |
| Registration | `0x6833E0` | name cap `0xB0` at `0x683484` |
| Animation names initializer | `0x2A53B20` | writes 54 records to table `0x5A00F00`, stride `0x10` |
| DIFF compact | `0x2935730` | four-vertex rounding via `and r13d, 0xFFFFFFFC` |

### 2.2 AE 1.11.240

| Function | RVA | Key evidence |
|---|---:|---|
| Animation ApplyMorphs | `0x6E6980` | same 16-byte prologue as OG; accessors at `0x6E6A32` / `0x6E6A52`; Geometry Evaluator at `0x6E6AE9`; `ret` at `0x6E6B22` |
| Batch wrapper | `0x6E8920` | `sub rsp, 0x1F0`; buffers `rsp+0x30` / `rsp+0x110`; reads `NiNode+0x170`, then `finalExpression+0x18` |
| Batch CALL | `0x6E8CDB` | `E8 A0 DC FF FF` → `0x6E6980` |
| Single wrapper | `0x6E8CF0` | one-element arrays; call at `0x6E8D62` |
| Single CALL | `0x6E8D62` | `E8 19 DC FF FF` → `0x6E6980` |
| Named Apply | `0x6E6840` | lookup inlined at `0x6E6890–0x6E6913`; FOD at `0x6E693C`; Geometry at `0x6E6953`; returns `bool` |
| Named Lookup | `0x6E6DB0` | still exists, but Named Apply does not call it |
| Geometry Evaluator | `0x6E53F0` | same 5-argument ABI as OG |
| FOD Evaluator | `0x6E5780` | same `(count, records, weights, geometry)` shape |
| DIFF Evaluator | `0x6E58A0` | same field offsets as OG |
| Primary Accessor | `0x22BC070` | stride `0x38` |
| Secondary Accessor | `0x22BC300` | stride `0x30` |
| Registration | `0x6E6090` | `mov ebp,[r13+0x10]`, `mov eax,0xB0`, `cmova` at `0x6E6134` |
| Animation names initializer | `0x1074C0` | writes 54 records to table `0x3216E10`, stride `0x10` |

## 3. Address Library

No local Address Library database was available. CommonLibF4's ID header exposes
`BSFaceGenAnimationData::Update` (`3139 / 2209139`) and
`UpdateMorphsFromLip` (`1550953 / 2209124`), but no IDs for the audited
ApplyMorphs, accessor, registration, or evaluator functions.

Status: **UNKNOWN**. Do not invent IDs and do not use another runtime's IDs.

## 4. Reproducibility

The extraction and disassembly commands are implemented in
`tools/research/pe_probe.py` and `tools/research/extract_channels.py`. The
public manifest is `assets/data/native_rva_catalog.json`.
