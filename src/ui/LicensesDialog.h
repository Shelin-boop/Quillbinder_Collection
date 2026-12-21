#pragma once
// Help > Third-Party Licenses (0.40): the program's own license and the parts of
// other projects the AppImage carries, each with its full license text
// (resources/licenses-android, made by packaging/android/collect-licenses-android.py).
class QWidget;
class QString;

namespace qb {

void showThirdPartyLicenses(QWidget *parent);
// (1.0, card N4) where a license file a part's build makes lies beside the program (Windows: its folder; Android: the assets)
QString externalLicenseFile(const QString &relative);

} // namespace qb
