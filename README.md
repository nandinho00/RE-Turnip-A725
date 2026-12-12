# Turnip AdrenoTools for Android

One AdrenoTools package for A6xx, A7xx and A8xx, built with NDK r29 and KGSL.

## RE-A725 gameplay baseline

EXP22 Auto FP16 reached RE9 gameplay on the POCO F5 with QSA b0d014f.
Subsequent RE-A725 experiments use this Mesa 26 Auto base.
[Reference, build recipe and EXP23 test](docs/RE-A725-exp23-renderizacao.md).

Run `bash build_turnip.sh` or **Build Turnip Unified Android** in Actions.
The ZIP is written to `turnip_workdir/`.

See the [RE-A725 investigation and validation notes](docs/RE-A725.md) for EXP07.
See the [Turnip and VKD3D integration notes](docs/RE-A725-integracao.md) for EXP10 and the Atomic64 counter probe.

