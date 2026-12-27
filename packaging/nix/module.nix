{ config, lib, pkgs, ... }:
let cfg = config.programs.quietpage;
in {
  options.programs.quietpage = {
    enable = lib.mkEnableOption "Quietpage, as an app and as a login session";
    package = lib.mkOption { type = lib.types.package; description = "The Quietpage package to use."; };
  };
  config = lib.mkIf cfg.enable {
    environment.systemPackages = [ cfg.package ];
    services.displayManager.sessionPackages = [ cfg.package ];
    security.pam.services.quietpage = { }; # the lock screen checks the password with it
    security.polkit.enable = true; # the session keeps the power button for itself
  };
}
