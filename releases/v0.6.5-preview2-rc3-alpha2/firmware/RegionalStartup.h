#pragma once
// Pure policy; does not grant RF permission. A fresh server job is still required.
struct RegionalStartup {
  static bool allowed(bool configured, bool profileValid, bool gatewayMode,
                      bool changing, bool locallyStopped) {
    return configured && profileValid && gatewayMode && !changing && !locallyStopped;
  }
};
