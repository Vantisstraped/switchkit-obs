#include "app-audio-dock.hpp"
#include "running-apps.hpp"

#include <obs-frontend-api.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>

static const char *APP_ID = "wasapi_process_output_capture";
static const char *DESKTOP_ID = "wasapi_output_capture";
static const char *MIC_ID = "wasapi_input_capture";
static const int WINDOW_PRIORITY_EXE = 2; // match any window of the same .exe

static bool IsAudioId(const char *id)
{
	return id && (!strcmp(id, APP_ID) || !strcmp(id, DESKTOP_ID) || !strcmp(id, MIC_ID));
}

static bool IsGlobalAudio(obs_source_t *source)
{
	bool global = false;
	for (uint32_t ch = 1; ch <= 6 && !global; ch++) {
		obs_source_t *s = obs_get_output_source(ch);
		global = s == source;
		obs_source_release(s);
	}
	return global;
}

static QString UniqueSourceName(const QString &base)
{
	QString name = base;
	for (int n = 2;; n++) {
		obs_source_t *existing = obs_get_source_by_name(name.toUtf8().constData());
		if (!existing)
			return name;
		obs_source_release(existing);
		name = QString("%1 %2").arg(base).arg(n);
	}
}

/* ------------------------------------------------------------------ */
/* LevelMeter                                                         */

LevelMeter::LevelMeter(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(6);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void LevelMeter::setLevel(float db, bool isMuted)
{
	if (!std::isfinite(db))
		db = -60.0f;
	db = std::clamp(db, -60.0f, 0.0f);
	// fast attack, gentle fall like a real mixer
	shown = db > shown ? db : std::max(db, shown - 1.6f);
	if (db >= hold) {
		hold = db;
		holdFrames = 40;
	} else if (--holdFrames <= 0) {
		hold = std::max(-60.0f, hold - 1.0f);
	}
	muted = isMuted;
	update();
}

void LevelMeter::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const QRect r = rect();
	QColor track = palette().color(QPalette::Base);
	p.fillRect(r, track.lightness() < 128 ? track.lighter(170) : track.darker(115));

	auto x = [&](float db) { return int(r.width() * (db + 60.0f) / 60.0f); };
	int w = x(shown);
	if (w > 0) {
		if (muted) {
			p.fillRect(QRect(0, 0, w, r.height()), QColor(120, 120, 120));
		} else {
			// green to -20 dB, yellow to -9 dB, red above
			int g = std::min(w, x(-20.0f));
			int y = std::min(w, x(-9.0f));
			p.fillRect(QRect(0, 0, g, r.height()), QColor(76, 175, 80));
			if (y > g)
				p.fillRect(QRect(g, 0, y - g, r.height()), QColor(230, 190, 50));
			if (w > y)
				p.fillRect(QRect(y, 0, w - y, r.height()), QColor(220, 70, 60));
		}
	}
	if (hold > -59.0f) {
		int hx = std::min(r.width() - 2, x(hold));
		p.fillRect(QRect(hx, 0, 2, r.height()), palette().color(QPalette::WindowText));
	}
}

/* ------------------------------------------------------------------ */
/* AudioRow                                                           */

AudioRow::AudioRow(obs_source_t *source, bool isApp_, bool isGlobal_, QWidget *parent)
	: QFrame(parent), isApp(isApp_), isGlobal(isGlobal_)
{
	weak = obs_source_get_weak_source(source);
	setObjectName("switchkitRow");
	setFrameShape(QFrame::NoFrame);

	icon = new QLabel(this);
	icon->setFixedSize(18, 18);
	name = new QLabel(QString::fromUtf8(obs_source_get_name(source)), this);
	name->setTextInteractionFlags(Qt::NoTextInteraction);
	QFont nf = name->font();
	nf.setBold(true);
	name->setFont(nf);
	name->setMinimumWidth(40);
	name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

	if (isApp) {
		obs_data_t *settings = obs_source_get_settings(source);
		exe = ExeFromWindowValue(QString::fromUtf8(obs_data_get_string(settings, "window")));
		obs_data_release(settings);
		QIcon appIcon;
		FriendlyNameForExe(exe, &appIcon);
		if (!appIcon.isNull())
			icon->setPixmap(appIcon.pixmap(16, 16));
		name->setToolTip(exe.isEmpty() ? QString("No app picked yet") : exe);
	} else {
		bool mic = !strcmp(obs_source_get_unversioned_id(source), MIC_ID);
		icon->setText(mic ? "Mic" : "PC");
		QFont f = icon->font();
		f.setPointSizeF(f.pointSizeF() * 0.7);
		icon->setFont(f);
		icon->setAlignment(Qt::AlignCenter);
		name->setToolTip(isGlobal ? QString("Global device from Settings > Audio (heard in every scene)")
					  : QString("Audio device source"));
	}

	muteButton = new QPushButton("Mute", this);
	muteButton->setCheckable(true);
	muteButton->setToolTip("Mute / unmute");
	muteButton->setFixedWidth(64);
	connect(muteButton, &QPushButton::clicked, this, [this](bool checked) {
		obs_source_t *s = Source();
		if (s) {
			obs_source_set_muted(s, checked);
			obs_source_release(s);
		}
	});

	QToolButton *more = new QToolButton(this);
	more->setText(QString::fromUtf8("⋯"));
	more->setToolTip("More");
	more->setPopupMode(QToolButton::InstantPopup);
	more->setAutoRaise(true);
	QMenu *menu = new QMenu(more);
	menu->addAction(isApp ? "Change app / properties..." : "Properties...", this, [this]() {
		obs_source_t *s = Source();
		if (s) {
			obs_frontend_open_source_properties(s);
			obs_source_release(s);
		}
	});
	menu->addAction("Filters (noise suppression, compressor...)", this, [this]() {
		obs_source_t *s = Source();
		if (s) {
			obs_frontend_open_source_filters(s);
			obs_source_release(s);
		}
	});
	menu->addAction("Reset volume to 100%", this, [this]() {
		if (fader)
			obs_fader_set_db(fader, 0.0f);
	});
	if (!isGlobal) {
		menu->addSeparator();
		menu->addAction("Remove from all scenes", this, [this]() {
			obs_source_t *s = Source();
			if (!s)
				return;
			QString n = QString::fromUtf8(obs_source_get_name(s));
			if (QMessageBox::question(window(), "Remove audio source",
						  QString("Remove \"%1\" from all scenes?").arg(n)) ==
			    QMessageBox::Yes)
				obs_source_remove(s);
			obs_source_release(s);
		});
	}
	more->setMenu(menu);

	slider = new QSlider(Qt::Horizontal, this);
	slider->setRange(0, 1000);
	slider->setPageStep(50);
	slider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	value = new QLabel(this);
	value->setFixedWidth(42);
	value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

	meter = new LevelMeter(this);

	auto *top = new QHBoxLayout;
	top->setSpacing(6);
	top->addWidget(icon);
	top->addWidget(name, 1);
	top->addWidget(muteButton);
	top->addWidget(more);

	auto *mid = new QHBoxLayout;
	mid->setSpacing(6);
	mid->addWidget(slider, 1);
	mid->addWidget(value);

	auto *col = new QVBoxLayout(this);
	col->setContentsMargins(6, 6, 6, 6);
	col->setSpacing(4);
	col->addLayout(top);
	col->addLayout(mid);
	col->addWidget(meter);

	fader = obs_fader_create(OBS_FADER_LOG);
	obs_fader_attach_source(fader, source);
	obs_fader_add_callback(fader, FaderChanged, this);

	volmeter = obs_volmeter_create(OBS_FADER_LOG);
	obs_volmeter_attach_source(volmeter, source);
	obs_volmeter_add_callback(volmeter, VolmeterUpdated, this);

	signal_handler_connect(obs_source_get_signal_handler(source), "mute", MuteChanged, this);

	connect(slider, &QSlider::valueChanged, this, [this](int v) {
		value->setText(QString("%1%").arg((v + 5) / 10));
		if (!updatingSlider && fader)
			obs_fader_set_deflection(fader, v / 1000.0f);
		if (fader) {
			float db = obs_fader_get_db(fader);
			slider->setToolTip(std::isfinite(db) ? QString("%1 dB").arg(db, 0, 'f', 1)
							     : QString("-inf dB (silent)"));
		}
	});

	SyncFromFader();
	SyncMute(obs_source_muted(source));
}

AudioRow::~AudioRow()
{
	if (fader) {
		obs_fader_remove_callback(fader, FaderChanged, this);
		obs_fader_detach_source(fader);
		obs_fader_destroy(fader);
		fader = nullptr;
	}
	if (volmeter) {
		obs_volmeter_remove_callback(volmeter, VolmeterUpdated, this);
		obs_volmeter_detach_source(volmeter);
		obs_volmeter_destroy(volmeter);
		volmeter = nullptr;
	}
	obs_source_t *s = Source();
	if (s) {
		signal_handler_disconnect(obs_source_get_signal_handler(s), "mute", MuteChanged, this);
		obs_source_release(s);
	}
	obs_weak_source_release(weak);
}

obs_source_t *AudioRow::Source() const
{
	return weak ? obs_weak_source_get_source(weak) : nullptr;
}

bool AudioRow::Is(obs_source_t *source) const
{
	return weak && obs_weak_source_references_source(weak, source);
}

void AudioRow::SyncFromFader()
{
	if (!fader)
		return;
	updatingSlider = true;
	slider->setValue(int(std::lround(obs_fader_get_deflection(fader) * 1000.0f)));
	updatingSlider = false;
	value->setText(QString("%1%").arg((slider->value() + 5) / 10));
}

void AudioRow::SyncMute(bool m)
{
	muted = m;
	muteButton->setChecked(m);
	muteButton->setText(m ? "Muted" : "Mute");
	slider->setEnabled(!m);
}

void AudioRow::TickMeter()
{
	float db = peakDb.exchange(-100.0f);
	meter->setLevel(db, muted);
}

void AudioRow::Flash()
{
	setStyleSheet("#switchkitRow { border: 2px solid palette(highlight); border-radius: 4px; }");
	QTimer::singleShot(1200, this, [this]() { setStyleSheet(QString()); });
}

void AudioRow::FaderChanged(void *data, float)
{
	auto *row = static_cast<AudioRow *>(data);
	QMetaObject::invokeMethod(row, [row]() { row->SyncFromFader(); }, Qt::QueuedConnection);
}

void AudioRow::VolmeterUpdated(void *data, const float *, const float peak[MAX_AUDIO_CHANNELS], const float *)
{
	auto *row = static_cast<AudioRow *>(data);
	float best = -100.0f;
	for (int i = 0; i < MAX_AUDIO_CHANNELS; i++)
		if (std::isfinite(peak[i]) && peak[i] > best)
			best = peak[i];
	float cur = row->peakDb.load();
	while (best > cur && !row->peakDb.compare_exchange_weak(cur, best)) {
	}
}

void AudioRow::MuteChanged(void *data, calldata_t *cd)
{
	auto *row = static_cast<AudioRow *>(data);
	bool m = calldata_bool(cd, "muted");
	QMetaObject::invokeMethod(row, [row, m]() { row->SyncMute(m); }, Qt::QueuedConnection);
}

/* ------------------------------------------------------------------ */
/* AppAudioDock                                                       */

AppAudioDock::AppAudioDock(QWidget *parent) : QWidget(parent)
{
	setMinimumWidth(220);

	apps = new AppComboBox(this);
	apps->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	apps->setMinimumContentsLength(12);
	apps->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	apps->setIconSize(QSize(16, 16));
	apps->setToolTip("Apps that are open right now. Apps playing sound are listed first.");
	connect(apps, &AppComboBox::aboutToShowPopup, this, &AppAudioDock::RefreshApps);

	addApp = new QPushButton("Add", this);
	addApp->setToolTip("Capture this app's sound on its own, with its own volume");
	connect(addApp, &QPushButton::clicked, this, &AppAudioDock::AddSelectedApp);

	auto *desktop = new QPushButton("+ Desktop audio", this);
	desktop->setToolTip("Everything your PC plays (like Streamlabs' Desktop Audio)");
	connect(desktop, &QPushButton::clicked, this, [this]() { AddDevice(false); });

	auto *mic = new QPushButton("+ Microphone", this);
	mic->setToolTip("Your default microphone");
	connect(mic, &QPushButton::clicked, this, [this]() { AddDevice(true); });

	auto *pickLabel = new QLabel("Capture a running app:", this);

	status = new QLabel(this);
	status->setWordWrap(true);
	status->hide();
	statusTimer.setSingleShot(true);
	connect(&statusTimer, &QTimer::timeout, status, &QLabel::hide);

	auto *pickRow = new QHBoxLayout;
	pickRow->setSpacing(6);
	pickRow->addWidget(apps, 1);
	pickRow->addWidget(addApp);

	auto *deviceRow = new QHBoxLayout;
	deviceRow->setSpacing(6);
	deviceRow->addWidget(desktop);
	deviceRow->addWidget(mic);

	auto headerLabel = [this](const QString &text) {
		auto *l = new QLabel(text, this);
		QFont f = l->font();
		f.setBold(true);
		f.setPointSizeF(f.pointSizeF() * 0.85);
		f.setCapitalization(QFont::AllUppercase);
		l->setFont(f);
		l->setContentsMargins(6, 8, 0, 0);
		return l;
	};

	auto *rowsHost = new QWidget;
	rowsLayout = new QVBoxLayout(rowsHost);
	rowsLayout->setContentsMargins(0, 0, 0, 0);
	rowsLayout->setSpacing(2);
	appsHeader = headerLabel("Apps");
	devicesHeader = headerLabel("Devices");
	emptyHint = new QLabel("No app audio yet. Pick an app above and click Add — "
			       "then drag its slider to set how loud it is on stream.",
			       rowsHost);
	emptyHint->setWordWrap(true);
	emptyHint->setContentsMargins(6, 8, 6, 0);
	rowsLayout->addWidget(appsHeader);
	rowsLayout->addWidget(emptyHint);
	rowsLayout->addWidget(devicesHeader);
	rowsLayout->addStretch(1);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setWidget(rowsHost);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);
	layout->addWidget(pickLabel);
	layout->addLayout(pickRow);
	layout->addLayout(deviceRow);
	layout->addWidget(status);
	layout->addWidget(scroll, 1);

	meterTimer.setInterval(33);
	connect(&meterTimer, &QTimer::timeout, this, [this]() {
		for (AudioRow *row : rows)
			row->TickMeter();
	});

	rebuildTimer.setSingleShot(true);
	connect(&rebuildTimer, &QTimer::timeout, this, &AppAudioDock::Rebuild);
}

AppAudioDock::~AppAudioDock()
{
	Shutdown();
}

void AppAudioDock::Start()
{
	if (started)
		return;
	started = true;
	signal_handler_t *sh = obs_get_signal_handler();
	signal_handler_connect(sh, "source_create", GlobalSourceEvent, this);
	signal_handler_connect(sh, "source_remove", GlobalSourceEvent, this);
	signal_handler_connect(sh, "source_destroy", GlobalSourceEvent, this);
	signal_handler_connect(sh, "source_rename", GlobalSourceEvent, this);
	RefreshApps();
	Rebuild();
	meterTimer.start();
}

void AppAudioDock::Shutdown()
{
	if (!started)
		return;
	started = false;
	signal_handler_t *sh = obs_get_signal_handler();
	signal_handler_disconnect(sh, "source_create", GlobalSourceEvent, this);
	signal_handler_disconnect(sh, "source_remove", GlobalSourceEvent, this);
	signal_handler_disconnect(sh, "source_destroy", GlobalSourceEvent, this);
	signal_handler_disconnect(sh, "source_rename", GlobalSourceEvent, this);
	meterTimer.stop();
	rebuildTimer.stop();
	ClearRows();
}

void AppAudioDock::GlobalSourceEvent(void *data, calldata_t *cd)
{
	obs_source_t *source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (source && !IsAudioId(obs_source_get_unversioned_id(source)))
		return;
	auto *dock = static_cast<AppAudioDock *>(data);
	QMetaObject::invokeMethod(dock, "ScheduleRebuild", Qt::QueuedConnection);
}

void AppAudioDock::ScheduleRebuild()
{
	if (started)
		rebuildTimer.start(150);
}

void AppAudioDock::ClearRows()
{
	for (AudioRow *row : rows)
		delete row;
	rows.clear();
	emptyHint->show();
}

void AppAudioDock::Rebuild()
{
	ClearRows();
	if (!started)
		return;

	std::vector<obs_source_t *> found;
	obs_enum_sources(
		[](void *param, obs_source_t *s) {
			if (IsAudioId(obs_source_get_unversioned_id(s)))
				static_cast<std::vector<obs_source_t *> *>(param)->push_back(obs_source_get_ref(s));
			return true;
		},
		&found);
	for (uint32_t ch = 1; ch <= 6; ch++) {
		obs_source_t *s = obs_get_output_source(ch);
		if (s && std::find(found.begin(), found.end(), s) == found.end())
			found.push_back(s);
		else
			obs_source_release(s);
	}

	struct Entry {
		obs_source_t *source;
		bool app, global;
		QString name;
	};
	std::vector<Entry> entries;
	for (obs_source_t *s : found) {
		if (!s)
			continue;
		entries.push_back({s, !strcmp(obs_source_get_unversioned_id(s), APP_ID), IsGlobalAudio(s),
				   QString::fromUtf8(obs_source_get_name(s))});
	}
	std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
		if (a.app != b.app)
			return a.app;
		if (a.global != b.global)
			return a.global;
		return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
	});

	int appCount = 0;
	int insertAt = rowsLayout->indexOf(emptyHint) + 1;
	for (const Entry &e : entries) {
		if (!e.app)
			continue;
		auto *row = new AudioRow(e.source, true, false, rowsLayout->parentWidget());
		rowsLayout->insertWidget(insertAt++, row);
		rows.push_back(row);
		appCount++;
	}
	int devAt = rowsLayout->indexOf(devicesHeader) + 1;
	for (const Entry &e : entries) {
		if (e.app)
			continue;
		auto *row = new AudioRow(e.source, false, e.global, rowsLayout->parentWidget());
		rowsLayout->insertWidget(devAt++, row);
		rows.push_back(row);
	}
	for (const Entry &e : entries)
		obs_source_release(e.source);

	emptyHint->setVisible(appCount == 0);
	devicesHeader->setVisible(rows.size() > size_t(appCount));
}

void AppAudioDock::RefreshApps()
{
	QString keep = apps->currentData(Qt::UserRole + 1).toString();
	apps->blockSignals(true);
	apps->clear();
	std::vector<RunningApp> list = ListRunningApps();
	for (const RunningApp &app : list) {
		QString text = app.friendlyName;
		if (app.playing)
			text += QString::fromUtf8("  • playing");
		apps->addItem(app.icon, text);
		int i = apps->count() - 1;
		apps->setItemData(i, app.windowValue, Qt::UserRole);
		apps->setItemData(i, app.exe, Qt::UserRole + 1);
		apps->setItemData(i, app.friendlyName, Qt::UserRole + 2);
		apps->setItemData(i, QString("%1\n%2").arg(app.exe, app.windowTitle), Qt::ToolTipRole);
		if (!keep.isEmpty() && app.exe.compare(keep, Qt::CaseInsensitive) == 0)
			apps->setCurrentIndex(i);
	}
	if (list.empty()) {
		apps->addItem("No open apps found");
		apps->setItemData(0, 0, Qt::UserRole - 1); // disable
	}
	apps->blockSignals(false);
	addApp->setEnabled(!list.empty());
}

AudioRow *AppAudioDock::FindRow(obs_source_t *source) const
{
	for (AudioRow *row : rows)
		if (row->Is(source))
			return row;
	return nullptr;
}

AudioRow *AppAudioDock::FindAppRow(const QString &exe) const
{
	for (AudioRow *row : rows)
		if (row->IsApp() && row->Exe().compare(exe, Qt::CaseInsensitive) == 0)
			return row;
	return nullptr;
}

void AppAudioDock::ShowStatus(const QString &text)
{
	status->setText(text);
	status->show();
	statusTimer.start(6000);
}

bool AppAudioDock::AddToCurrentScene(obs_source_t *source)
{
	obs_source_t *sceneSource = obs_frontend_preview_program_mode_active()
					    ? obs_frontend_get_current_preview_scene()
					    : obs_frontend_get_current_scene();
	if (!sceneSource)
		return false;
	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	obs_sceneitem_t *item = scene ? obs_scene_add(scene, source) : nullptr;
	obs_source_release(sceneSource);
	return item != nullptr;
}

void AppAudioDock::AddSelectedApp()
{
	QString windowValue = apps->currentData(Qt::UserRole).toString();
	QString exe = apps->currentData(Qt::UserRole + 1).toString();
	QString friendly = apps->currentData(Qt::UserRole + 2).toString();
	if (windowValue.isEmpty())
		return;

	if (AudioRow *existing = FindAppRow(exe)) {
		existing->Flash();
		ShowStatus(QString("%1 is already captured — use its slider below.").arg(friendly));
		return;
	}

	QString name = UniqueSourceName(friendly + " Audio");
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "window", windowValue.toUtf8().constData());
	obs_data_set_int(settings, "priority", WINDOW_PRIORITY_EXE);
	obs_source_t *source = obs_source_create(APP_ID, name.toUtf8().constData(), settings, nullptr);
	obs_data_release(settings);
	if (!source) {
		ShowStatus("Couldn't create the app audio source. Application Audio Capture needs Windows 10 2004 or newer.");
		return;
	}
	bool added = AddToCurrentScene(source);
	obs_source_release(source);

	Rebuild();
	if (AudioRow *row = FindAppRow(exe))
		row->Flash();
	ShowStatus(added ? QString("Added %1. Drag its slider to set how loud it is.").arg(friendly)
			 : QString("Added %1, but there's no scene to put it in yet.").arg(friendly));
}

void AppAudioDock::AddDevice(bool microphone)
{
	const char *id = microphone ? MIC_ID : DESKTOP_ID;
	const char *what = microphone ? "microphone" : "desktop audio";

	// Streamlabs users usually already have these as global devices.
	for (uint32_t ch = 1; ch <= 6; ch++) {
		obs_source_t *s = obs_get_output_source(ch);
		if (s && !strcmp(obs_source_get_unversioned_id(s), id)) {
			if (AudioRow *row = FindRow(s))
				row->Flash();
			ShowStatus(QString("OBS already captures your %1 in every scene (Settings > Audio). "
					   "Its slider is below.")
					   .arg(what));
			obs_source_release(s);
			return;
		}
		obs_source_release(s);
	}

	QString name = UniqueSourceName(microphone ? "Microphone" : "Desktop Audio");
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "device_id", "default");
	obs_source_t *source = obs_source_create(id, name.toUtf8().constData(), settings, nullptr);
	obs_data_release(settings);
	if (!source)
		return;
	AddToCurrentScene(source);
	Rebuild();
	if (AudioRow *row = FindRow(source))
		row->Flash();
	obs_source_release(source);
	ShowStatus(QString("Added your default %1.").arg(what));
}
