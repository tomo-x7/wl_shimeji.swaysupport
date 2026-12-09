{ lib, stdenv, pkg-config, json_c, wl_shimeji-unwrapped }:

stdenv.mkDerivation {
  pname = "swaysupport";
  version = "0.1.0";
  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [ ../LICENSE ../Makefile ../src ../tests ];
  };

  nativeBuildInputs = [ pkg-config ];
  buildInputs = [ json_c wl_shimeji-unwrapped ];
  makeFlags = [
    "PREFIX=$(out)"
    "WL_SHIMEJI_PREFIX=${wl_shimeji-unwrapped}"
  ];

  doCheck = true;

  meta = {
    description = "Sway window interaction plugin for wl_shimeji";
    license = lib.licenses.gpl2Plus;
    platforms = lib.platforms.linux;
  };
}
