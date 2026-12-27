# Quietpage's Terminal tab. nixpkgs only has the Qt 5 version; this is the commit Arch packages.
{ stdenv, fetchFromGitHub, qt6 }:
stdenv.mkDerivation {
  pname = "qmltermwidget";
  version = "2.0.0-git1";
  src = fetchFromGitHub {
    owner = "Swordfish90";
    repo = "qmltermwidget";
    rev = "ce8e09ad4daeb9fe59b60d6b228b0f7cf4055e16";
    hash = "sha256-SwxYIwZvraVtvgg00oHu8cEDQfWr196Z6mcM6LlFMJA=";
  };
  nativeBuildInputs = [ qt6.qmake ];
  buildInputs = [ qt6.qtbase qt6.qtdeclarative ];
  # Its list of files to install has most of them twice
  postPatch = ''
    substituteInPlace qmltermwidget.pro --replace-fail '$$[QT_INSTALL_QML]' '$$PREFIX/${qt6.qtbase.qtQmlPrefix}' \
      --replace-fail 'assets colorschemes colorschemes2 kblayouts kblayouts2 scrollbar' 'assets'
  '';
  dontWrapQtApps = true;
}
