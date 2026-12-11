#include "switch-guide.hpp"
#include "settings.hpp"

#include <obs-frontend-api.h>
#include <obs.h>

#include <QAction>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QUrl>
#include <QVBoxLayout>

static QPointer<SwitchGuide> openGuide;

static QMainWindow *MainWindow()
{
	return static_cast<QMainWindow *>(obs_frontend_get_main_window());
}

void SwitchGuide::Open()
{
	if (!openGuide) {
		openGuide = new SwitchGuide(MainWindow());
		openGuide->setAttribute(Qt::WA_DeleteOnClose);
	}
	SwitchKitSettings::SetGuideSeen();
	openGuide->show();
	openGuide->raise();
	openGuide->activateWindow();
}

static QLabel *Para(const QString &text, QWidget *parent)
{
	auto *l = new QLabel(text, parent);
	l->setWordWrap(true);
	l->setTextFormat(Qt::RichText);
	return l;
}

SwitchGuide::SwitchGuide(QWidget *parent) : QDialog(parent)
{
	setWindowTitle("Coming from Streamlabs?");
	resize(560, 680);

	auto *body = new QWidget;
	auto *col = new QVBoxLayout(body);
	col->setSpacing(12);

	col->addWidget(Para("<b>Welcome to OBS.</b> Most of what you had in Streamlabs Desktop is here too — "
			    "these four steps get you streaming with the same setup.",
			    body));

	/* 1. scenes */
	auto *scenes = new QGroupBox("1. Bring your scenes over", body);
	auto *sl = new QVBoxLayout(scenes);
	sl->addWidget(Para("OBS can read your Streamlabs scene collections directly. In the window that opens, "
			   "use the <i>automatic search</i> button — your Streamlabs collections show up in the "
			   "list. Tick the ones you want, click <i>Import</i>, then pick one from the "
			   "<i>Scene Collection</i> menu.",
			   scenes));
	auto *importBtn = new QPushButton("Import Streamlabs scenes...", scenes);
	connect(importBtn, &QPushButton::clicked, this, &SwitchGuide::ImportScenes);
	auto *ir = new QHBoxLayout;
	ir->addWidget(importBtn);
	ir->addStretch(1);
	sl->addLayout(ir);
	col->addWidget(scenes);

	/* 2. widgets */
	auto *widgets = new QGroupBox("2. Re-add your Streamlabs widgets", body);
	auto *wl = new QVBoxLayout(widgets);
	wl->addWidget(Para("Alerts, chat box, goals and other widgets still run from your Streamlabs account. "
			   "On streamlabs.com open the widget, copy its <i>Widget URL</i> and paste it here. "
			   "It's added to the current scene as a Browser source.",
			   widgets));
	auto *form = new QFormLayout;
	widgetUrl = new QLineEdit(widgets);
	widgetUrl->setPlaceholderText("https://streamlabs.com/alert-box/v3/...");
	widgetName = new QLineEdit(widgets);
	widgetName->setPlaceholderText("Alert Box");
	widgetW = new QSpinBox(widgets);
	widgetW->setRange(16, 7680);
	widgetW->setValue(800);
	widgetH = new QSpinBox(widgets);
	widgetH->setRange(16, 4320);
	widgetH->setValue(600);
	auto *size = new QHBoxLayout;
	size->addWidget(widgetW);
	size->addWidget(new QLabel("x", widgets));
	size->addWidget(widgetH);
	size->addStretch(1);
	form->addRow("Widget URL", widgetUrl);
	form->addRow("Name", widgetName);
	form->addRow("Size", size);
	wl->addLayout(form);

	connect(widgetUrl, &QLineEdit::textChanged, this, [this](const QString &t) {
		struct Preset {
			const char *match, *name;
			int w, h;
		};
		static const Preset presets[] = {
			{"alert-box", "Alert Box", 800, 600},   {"chat-box", "Chat Box", 400, 600},
			{"goal", "Goal", 600, 200},             {"event-list", "Event List", 400, 500},
			{"donation-ticker", "Tip Ticker", 600, 60}, {"viewer-count", "Viewer Count", 300, 80},
		};
		for (const Preset &p : presets) {
			if (t.contains(p.match, Qt::CaseInsensitive)) {
				widgetName->setPlaceholderText(p.name);
				widgetW->setValue(p.w);
				widgetH->setValue(p.h);
				return;
			}
		}
		widgetName->setPlaceholderText("Streamlabs Widget");
	});

	widgetStatus = new QLabel(widgets);
	widgetStatus->setWordWrap(true);
	auto *addW = new QPushButton("Add widget to current scene", widgets);
	connect(addW, &QPushButton::clicked, this, &SwitchGuide::AddWidget);
	auto *wr = new QHBoxLayout;
	wr->addWidget(addW);
	wr->addWidget(widgetStatus, 1);
	wl->addLayout(wr);
	col->addWidget(widgets);

	/* 3. audio */
	auto *audio = new QGroupBox("3. Set up app audio", body);
	auto *al = new QVBoxLayout(audio);
	al->addWidget(Para("The <b>App Audio</b> panel lets you pick any app that's running (Spotify, Discord, "
			   "a game...) and give it its own volume slider, like Streamlabs' app audio capture. "
			   "Your desktop audio and mic from Settings > Audio are in there too.",
			   audio));
	auto *showAudio = new QPushButton("Show the App Audio panel", audio);
	connect(showAudio, &QPushButton::clicked, this, &SwitchGuide::ShowAudioDock);
	auto *ar = new QHBoxLayout;
	ar->addWidget(showAudio);
	ar->addStretch(1);
	al->addLayout(ar);
	col->addWidget(audio);

	/* 4. cheat sheet */
	auto *where = new QGroupBox("4. Where things are in OBS", body);
	auto *grid = new QGridLayout(where);
	grid->setHorizontalSpacing(16);
	grid->setColumnStretch(1, 1);
	const char *rowsText[][2] = {
		{"Go Live", "Settings > Stream (connect your account or paste a stream key), then "
			    "<i>Start Streaming</i> in Controls"},
		{"Scene collections", "<i>Scene Collection</i> menu at the top"},
		{"Audio mixer / app audio", "<i>App Audio</i> panel (this plugin) or the Audio Mixer panel"},
		{"Widgets", "Browser sources with your widget URL (step 2)"},
		{"Editor layout", "<i>Docks</i> menu — drag panels anywhere, then Docks > Lock Docks"},
		{"Streamlabs chat / activity feed", "Docks > Custom Browser Docks, paste the page's URL"},
		{"Recording & replay buffer", "Settings > Output"},
		{"Studio mode", "<i>Studio Mode</i> button in Controls"},
		{"Hotkeys", "Settings > Hotkeys"},
		{"Themes", "Settings > Appearance"},
	};
	int r = 0;
	for (auto &row : rowsText) {
		auto *k = new QLabel(QString("<b>%1</b>").arg(row[0]), where);
		k->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		grid->addWidget(k, r, 0);
		grid->addWidget(Para(row[1], where), r, 1);
		r++;
	}
	col->addWidget(where);
	col->addStretch(1);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(body);

	auto *showOnStart = new QCheckBox("Show this when OBS starts", this);
	showOnStart->setChecked(SwitchKitSettings::ShowGuideOnStart());
	connect(showOnStart, &QCheckBox::toggled, this, [](bool on) { SwitchKitSettings::SetShowGuideOnStart(on); });

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

	auto *bottom = new QHBoxLayout;
	bottom->addWidget(showOnStart);
	bottom->addStretch(1);
	bottom->addWidget(buttons);

	auto *layout = new QVBoxLayout(this);
	layout->addWidget(scroll, 1);
	layout->addLayout(bottom);
}

void SwitchGuide::ImportScenes()
{
	QAction *action = MainWindow()->findChild<QAction *>("actionImportSceneCollection");
	if (action) {
		action->trigger();
	} else {
		QMessageBox::information(this, "Import scenes",
					 "Open Scene Collection > Import from the menu bar at the top of OBS.");
	}
}

void SwitchGuide::AddWidget()
{
	QString url = widgetUrl->text().trimmed();
	QUrl parsed(url, QUrl::StrictMode);
	if (url.isEmpty() || !parsed.isValid() || (parsed.scheme() != "https" && parsed.scheme() != "http")) {
		widgetStatus->setText("Paste the full widget URL (starts with https://).");
		return;
	}

	QString name = widgetName->text().trimmed();
	if (name.isEmpty())
		name = widgetName->placeholderText();
	QString unique = name;
	for (int n = 2;; n++) {
		obs_source_t *existing = obs_get_source_by_name(unique.toUtf8().constData());
		if (!existing)
			break;
		obs_source_release(existing);
		unique = QString("%1 %2").arg(name).arg(n);
	}

	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "url", url.toUtf8().constData());
	obs_data_set_int(settings, "width", widgetW->value());
	obs_data_set_int(settings, "height", widgetH->value());
	obs_source_t *source = obs_source_create("browser_source", unique.toUtf8().constData(), settings, nullptr);
	obs_data_release(settings);
	if (!source) {
		widgetStatus->setText("Couldn't create a Browser source (is the browser plugin installed?).");
		return;
	}

	obs_source_t *sceneSource = obs_frontend_preview_program_mode_active()
					    ? obs_frontend_get_current_preview_scene()
					    : obs_frontend_get_current_scene();
	obs_scene_t *scene = sceneSource ? obs_scene_from_source(sceneSource) : nullptr;
	bool added = scene && obs_scene_add(scene, source);
	obs_source_release(sceneSource);
	obs_source_release(source);

	if (added) {
		widgetStatus->setText(QString("Added \"%1\".").arg(unique));
		widgetUrl->clear();
		widgetName->clear();
	} else {
		widgetStatus->setText("Create a scene first, then add the widget.");
	}
}

void SwitchGuide::ShowAudioDock()
{
	QDockWidget *dock = MainWindow()->findChild<QDockWidget *>("switchkit_app_audio");
	if (!dock)
		return;
	dock->setVisible(true);
	dock->raise();
}
