# 云端/任意 Linux 一键验证：界面 + 地图
#   docker build -t pzappqt .
#   docker run --rm -v "$PWD/out:/out" pzappqt
FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential qtbase5-dev qt5-qmake qtbase5-dev-tools \
        libqt5serialport5-dev libqt5sql5-sqlite fonts-wqy-zenhei \
    && rm -rf /var/lib/apt/lists/*

COPY PzAppQt /src/PzAppQt
WORKDIR /src/PzAppQt

# 编译
RUN qmake PzAppQt.pro CONFIG+=release -o Makefile.release && make -f Makefile.release -j"$(nproc)"

# 冒烟自检：打开导航页 → 加载精简底图 → 截图；日志打印到 stdout
CMD ["bash", "-lc", "mkdir -p /out && QT_QPA_PLATFORM=offscreen PZ_DATA_DIR=/src/PzAppQt/data PZ_SMOKE_WKS=/src/PzAppQt/data/map/Rwanda_ci.wks PZ_SMOKE_PNG=/out/smoke_map.png ./PzAppQt 2>&1 | tee /out/smoke.log; test -s /out/smoke_map.png && echo 'SMOKE ARTIFACT OK'"]