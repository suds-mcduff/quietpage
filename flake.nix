{
  description = "Quietpage, a quiet e-book and audiobook reader for touch screens";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";

  outputs = { self, nixpkgs }:
    let each = nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ];
    in {
      packages = each (system: let pkgs = nixpkgs.legacyPackages.${system}; in {
        default = pkgs.callPackage ./packaging/nix/package.nix { qmltermwidget = pkgs.callPackage ./packaging/nix/qmltermwidget.nix { }; };
      });
      nixosModules.default = { lib, pkgs, ... }: {
        imports = [ ./packaging/nix/module.nix ];
        programs.quietpage.package = lib.mkDefault self.packages.${pkgs.stdenv.hostPlatform.system}.default;
      };
      checks = each (system: {
        session = nixpkgs.legacyPackages.${system}.testers.runNixOSTest (import ./packaging/nix/test.nix { module = self.nixosModules.default; });
      });
    };
}
