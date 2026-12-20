{ lib, stdenv, cmake, ninja, qt6 }:

stdenv.mkDerivation {
  pname = "lokomotiv-stats";
  version = "14.0";

  src = ./src;

  nativeBuildInputs = [
    cmake
    ninja
    qt6.wrapQtAppsHook
  ];

  buildInputs = [
    qt6.qtbase
  ];

  cmakeBuildType = "Release";

  installPhase = ''
    runHook preInstall
    install -Dm755 lokomotiv-stats \
      $out/bin/lokomotiv-stats
    runHook postInstall
  '';

  meta = {
    description = "Lokomotiv hockey statistics manager";
    mainProgram = "lokomotiv-stats";
    platforms = lib.platforms.linux;
  };
}
