#pragma once

#include <QComboBox>
#include <QFrame>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <vector>

#include <obs.h>

class QLabel;
class QPushButton;
class QSlider;
class QVBoxLayout;

// Combo box that refreshes its contents right before the list opens, so the
// app list is always current.
class AppComboBox : public QComboBox {
	Q_OBJECT
public:
	using QComboBox::QComboBox;
	void showPopup() override
	{
		emit aboutToShowPopup();
		QComboBox::showPopup();
	}
signals:
	void aboutToShowPopup();
};

class LevelMeter : public QWidget {
	Q_OBJECT
public:
	explicit LevelMeter(QWidget *parent = nullptr);
	void setLevel(float db, bool muted);
	QSize sizeHint() const override { return {120, 6}; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	float shown = -60.0f;
	float hold = -60.0f;
	int holdFrames = 0;
	bool muted = false;
};

class AudioRow : public QFrame {
	Q_OBJECT
public:
	AudioRow(obs_source_t *source, bool isApp, bool isGlobal, QWidget *parent);
	~AudioRow() override;

	void TickMeter();
	bool IsApp() const { return isApp; }
	QString Exe() const { return exe; }
	void Flash();
	bool Is(obs_source_t *source) const;

private:
	void SyncFromFader();
	void SyncMute(bool muted);
	obs_source_t *Source() const; // strong ref or null, caller releases

	static void FaderChanged(void *data, float db);
	static void VolmeterUpdated(void *data, const float magnitude[MAX_AUDIO_CHANNELS],
				    const float peak[MAX_AUDIO_CHANNELS], const float input_peak[MAX_AUDIO_CHANNELS]);
	static void MuteChanged(void *data, calldata_t *cd);

	obs_weak_source_t *weak = nullptr;
	obs_fader_t *fader = nullptr;
	obs_volmeter_t *volmeter = nullptr;
	std::atomic<float> peakDb{-100.0f};
	bool isApp;
	bool isGlobal;
	bool muted = false;
	bool updatingSlider = false;
	QString exe;

	QLabel *icon;
	QLabel *name;
	QLabel *value;
	QSlider *slider;
	QPushButton *muteButton;
	LevelMeter *meter;
};

class AppAudioDock : public QWidget {
	Q_OBJECT
public:
	explicit AppAudioDock(QWidget *parent = nullptr);
	~AppAudioDock() override;

	void Start();    // after OBS finished loading
	void Shutdown(); // OBS exiting: drop every source reference
	void ClearRows();

public slots:
	void ScheduleRebuild();

private:
	void RefreshApps();
	void AddSelectedApp();
	void AddDevice(bool microphone);
	void Rebuild();
	bool AddToCurrentScene(obs_source_t *source);
	void ShowStatus(const QString &text);
	AudioRow *FindRow(obs_source_t *source) const;
	AudioRow *FindAppRow(const QString &exe) const;

	static void GlobalSourceEvent(void *data, calldata_t *cd);

	AppComboBox *apps;
	QPushButton *addApp;
	QLabel *status;
	QTimer statusTimer;
	QVBoxLayout *rowsLayout;
	QLabel *appsHeader;
	QLabel *devicesHeader;
	QLabel *emptyHint;
	QTimer meterTimer;
	QTimer rebuildTimer;
	std::vector<AudioRow *> rows;
	bool started = false;
};
