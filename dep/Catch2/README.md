# Catch2

Basis bundles [Catch2 v3.16.1](https://github.com/catchorg/Catch2/releases/tag/v3.16.1)
under the [Boost Software License 1.0](LICENSE.txt). The test executable
uses a custom main to register Rack models before running Catch2. The plugin
does not link or package Catch2.

The amalgamated header and source come from the upstream
[extras directory](https://github.com/catchorg/Catch2/tree/08092139210881f01a34e60c5f2fd6afa0ea4024/extras).
The [license](https://github.com/catchorg/Catch2/blob/08092139210881f01a34e60c5f2fd6afa0ea4024/LICENSE.txt)
comes from the same commit. All three files are unmodified.

Verify with `shasum -a 256 dep/Catch2/{LICENSE.txt,catch_amalgamated.*}`
from the repository root.

```text
c9bff75738922193e67fa726fa225535870d2aa1059f91452c411736284ad566  dep/Catch2/LICENSE.txt
51cbc6feeb16cdc8f37d757161526983409b4a82f96463f886e65528a2eff39b  dep/Catch2/catch_amalgamated.cpp
f354576b9fe94f110dc4cc2210e6288c8d4915132f9ff97a57e61798eb9ad541  dep/Catch2/catch_amalgamated.hpp
```
