// Author: Jorge Echavarria
#include "Translation/PulseTranslation.h"
#include "mlir/Tools/mlir-translate/MlirTranslateMain.h"
int main(int argc, char **argv) {
  mqss::mqssci::translation::registerPulseTranslations();
  return mlir::failed(
      mlir::mlirTranslateMain(argc, argv, "MQSS Pulse translation component"));
}
