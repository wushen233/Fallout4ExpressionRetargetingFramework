# FERF Architecture

## 1. Purpose

FERF maps Fallout 4 native FaceGen expression channels to resource-local morph
records that may use names and interpolation schemes unrelated to the native
head convention. It is not a replacement FaceGen implementation.

## 2. Layering

```text
Runtime-independent core
  channel catalog
  retargeting graph
  profile / mapping schema
       |
       v
Runtime ABI boundary
  OG 1.10.163 profile
  AE 1.11.240 profile
  verified RVAs, prologues, CALL targets
       |
       v
Native backend (future)
  resource-local MorphRecord resolver
  native record batch
  verified native reset/commit before evaluation
  native Geometry Evaluator
       |
       v
FaceGen geometry submission
```

The core must not include an RVA, a `BSTriShape*` offset, or a native calling
convention. Runtime-specific code must not leak into profile storage or graph
evaluation.

## 3. Data model

```text
Actor
  -> Race / Profile
    -> HeadPart
      -> Geometry / Resource
        -> MorphName
          -> LocalMorphRecord
```

A global `MorphName -> index` map is forbidden. The same name may have a
different index, vertex domain, and delta in another resource.

## 4. Retargeting graph

FERF-01 implements a runtime-independent graph with:

- one-to-one and one-to-many mappings;
- many-to-one additive merge;
- scale, bias, clamp, inversion, threshold;
- linear, quadratic, cubic, and smoothstep response;
- disabled mappings.

Corrective and conditional mappings are intentionally deferred; no empty class
or fake API is introduced for them.

Example:

```toml
[[mapping]]
source = "JawOpen"
targets = { Custom_Mouth_Open = 1.0 }

[[mapping]]
source = "LSmile"
targets = { Custom_Mouth_Joy = 0.8, Custom_Eye_Joy_L = 0.4 }
```

The TOML schema is a design target, not a FERF-01 loader contract.

## 5. Runtime profile

Each profile owns:

- runtime version identity;
- ApplyMorphs RVA and prologue fingerprint;
- batch and single CALL sites and displacement checks;
- accessor, registration, and evaluator RVAs;
- evidence status for every address.

No profile is derived from another profile by offset arithmetic.

## 6. Diagnostic plugin

`FERF.dll` is a fail-closed diagnostic shell through FERF-02:

- selects only OG 1.10.163 or AE 1.11.240;
- verifies the ApplyMorphs prologue and both CALL targets;
- installs read-only dispatcher/reset/commit observers only when explicitly
  enabled;
- records call counts and count ranges without formatting per frame;
- never reads or writes expression arrays, FOD vertices, or dynamic vertices.

The hook is default-off. Runtime acceptance has not been performed.

## 7. Safety boundaries

FERF-02 does not:

- modify native expression arrays;
- modify TESNPC morph sliders;
- modify FOD or dynamic triangle vertices;
- patch fixed array bounds;
- call the Geometry Evaluator;
- install a hook on an unverified image;
- modify `Fallout4.exe` on disk;
- deploy itself to a game directory.

The Geometry Evaluator is the eventual native backend boundary, but it is
additive: it reads and rewrites the current dynamic buffer. Weight 0 is not a
reset, and direct repeated absolute-weight calls accumulate. A stable-basis
reset or a proven delta-tracking scheme is a hard gate, not an implementation
detail.
