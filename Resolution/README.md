# iOS internal render resolution policy (backend-neutral)
Portable C99 source; select automatic or a manual internal quality. This is an allocation policy, not a post-process scaler. Pass its chosen percentage to the actual backend's render target allocator at a safe frame boundary, keeping original logical GamePad dimensions and texture sampler/viewport transformations. Quality changes cannot alter simulation clock, touch coordinates or FPS preference. Auto steps above 1x only using measured GPU utilization and actual missed presentation deadlines plus memory headroom, render target allocation estimate, device limit, drawable fit, and thermal state.

Use a conservative bytesForOneXTargets that covers scaled color/depth/postprocess/transient allocations and foreseeable special-effect targets; extraGPUBytesBudget is an incremental budget above baseline after safety reserves, not OS total RAM. Pass 0 when unavailable. The policy holds quality through loading and disallows aggressive adaptive increases in insufficient conditions. A 1x baseline is expected to fit; if it does not, fail gracefully in backend or implement verified lower quality, not a fake successful allocation. The policy uses nominal device telemetry supplied by the caller and does not measure hardware itself.

Compile and run unit tests:
```
cc -std=c99 -Wall -Wextra -Werror -pedantic -O2 CSRenderScale.c test_scale.c -lm -o /tmp/cs-scale-test
/tmp/cs-scale-test
```
Tests passed on Linux; iOS hardware telemetry, render allocations and title integration are unverified.
