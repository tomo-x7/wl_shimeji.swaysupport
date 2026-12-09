{
  description = "Sway window interaction plugin for wl_shimeji";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs/nixos-unstable";
    wl_shimeji = {
      url = "git+https://github.com/CluelessCatBurger/wl_shimeji?submodules=1";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = { self, nixpkgs, wl_shimeji, ... }:
    let
      forSystems = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
    in {
      packages = forSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          upstream = wl_shimeji.packages.${system};
          swaysupport = pkgs.callPackage ./nix/package.nix {
            inherit (upstream) wl_shimeji-unwrapped;
          };
        in {
          inherit swaysupport;
          default = swaysupport;
        });

      devShells = forSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          upstream = wl_shimeji.packages.${system};
        in {
          default = pkgs.mkShell {
            nativeBuildInputs = [ pkgs.pkg-config pkgs.gnumake ];
            buildInputs = [ pkgs.json_c upstream.wl_shimeji-unwrapped ];
            WL_SHIMEJI_PREFIX = upstream.wl_shimeji-unwrapped;
          };
        });

      checks = forSystems (system: {
        default = self.packages.${system}.swaysupport;
      });
    };
}
