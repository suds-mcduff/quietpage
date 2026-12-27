# Logs in to the Quietpage session in a virtual machine, locks it and types the password. The pictures show how it went.
{ module }:
{
  name = "quietpage-session";
  nodes.machine = {
    imports = [ module ];
    programs.quietpage.enable = true;
    users.users.reader = { isNormalUser = true; password = "paper"; };
    services.displayManager = { sddm.enable = true; sddm.wayland.enable = true; defaultSession = "quietpage"; autoLogin = { enable = true; user = "reader"; }; };
    virtualisation.memorySize = 2048;
  };
  testScript = ''
    machine.wait_until_succeeds("pgrep -x quietpage", timeout=180)
    machine.sleep(10)
    machine.screenshot("library")
    machine.succeed("test -e /etc/pam.d/quietpage", "systemd-inhibit --list | grep Quietpage", "pgrep -x quietpage")
    machine.succeed("pkill -USR1 -x quietpage")
    machine.sleep(4)
    machine.succeed("pkill -USR1 -x quietpage")
    machine.sleep(4)
    machine.screenshot("locked")
    machine.send_chars("paper\n")
    machine.sleep(5)
    machine.screenshot("unlocked")
    machine.succeed("pgrep -x quietpage")
  '';
}
