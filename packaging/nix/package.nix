# Built by the flake.nix at the top of the repository. The fonts are the ones listed in fonts/fonts.txt.
{ lib, stdenv, fetchurl, linkFarm, cmake, pkg-config, qt6, kdePackages, qmltermwidget, mupdf, pam, zlib, python3Packages,
  labwc, wlr-randr, mpv, ffmpeg, pulseaudio, procps, xournalpp, rclone, libnfs, openssh, networkmanager, gawk, systemd, coreutils, gnused, gnugrep }:
let
  base = "https://raw.githubusercontent.com/google/fonts/3a82a6c599053207d17ea087d97325dede9e62ee/ofl";
  lines = builtins.filter (l: l != "" && !lib.hasPrefix "#" l) (lib.splitString "\n" (builtins.readFile ../../fonts/fonts.txt));
  fonts = linkFarm "quietpage-fonts" (map (l: let f = lib.splitString " " l; in {
    name = builtins.elemAt f 1;
    path = fetchurl { name = builtins.elemAt f 1; url = "${base}/${builtins.elemAt f 2}"; sha256 = builtins.elemAt f 0; };
  }) lines);
  path = lib.makeBinPath [ labwc wlr-randr mpv ffmpeg pulseaudio procps xournalpp rclone libnfs openssh networkmanager gawk systemd coreutils gnused gnugrep ];
in stdenv.mkDerivation {
  pname = "quietpage";
  version = builtins.head (builtins.match ".*project[(]quietpage VERSION ([0-9.]+).*" (builtins.readFile ../../CMakeLists.txt));
  src = ../..;
  nativeBuildInputs = [ cmake pkg-config qt6.wrapQtAppsHook python3Packages.fonttools ];
  buildInputs = [ qt6.qtbase qt6.qtdeclarative qt6.qtwayland kdePackages.layer-shell-qt kdePackages.polkit-qt-1 qmltermwidget mupdf pam zlib ];
  postPatch = "patchShebangs fonts";
  cmakeFlags = [ "-DBUILD_TESTING=OFF" "-DFONT_DOWNLOADS=${fonts}" ];
  dontWrapQtApps = true;
  # Not wrapQtApp: that renames the program, and labwc's rc.xml finds it with "pkill -x quietpage".
  postFixup = ''
    mkdir -p $out/libexec
    mv $out/bin/quietpage $out/libexec/quietpage
    makeQtWrapper $out/libexec/quietpage $out/bin/quietpage --prefix PATH : ${path}
    wrapProgram $out/bin/quietpage-session --prefix PATH : ${path}
  '';
  passthru.providedSessions = [ "quietpage" ];
  meta = { description = "A quiet e-book and audiobook reader for touch screens, as a login session or an app"; homepage = "https://github.com/suds-mcduff/quietpage"; license = lib.licenses.agpl3Plus; mainProgram = "quietpage"; platforms = lib.platforms.linux; };
}
