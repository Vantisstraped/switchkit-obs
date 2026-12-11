#pragma once

#include <QDialog>

class QLineEdit;
class QSpinBox;
class QLabel;

// "Coming from Streamlabs?" window: import scenes, re-add Streamlabs widgets,
// find the App Audio dock, and a where-did-it-go cheat sheet.
class SwitchGuide : public QDialog {
	Q_OBJECT
public:
	static void Open();

private:
	explicit SwitchGuide(QWidget *parent);
	void ImportScenes();
	void AddWidget();
	void ShowAudioDock();

	QLineEdit *widgetUrl;
	QLineEdit *widgetName;
	QSpinBox *widgetW;
	QSpinBox *widgetH;
	QLabel *widgetStatus;
};
