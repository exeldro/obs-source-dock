#include "source-dock.hpp"
#include <obs-module.h>
#include <QGuiApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QWidgetAction>
#include <QWindow>
#include <QScreen>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QSplitter>
#include <QFont>
#include <QPainter>
#include <QFontDialog>
#include <QColorDialog>
#include <QTimer>
#include <QMouseEvent>

#include "media-control.hpp"
#include "source-dock-settings.hpp"
#include "version.h"
#include "graphics/matrix4.h"

#ifndef QT_UTF8
#define QT_UTF8(str) QString::fromUtf8(str)
#endif
#ifndef QT_TO_UTF8
#define QT_TO_UTF8(str) str.toUtf8().constData()
#endif

#define ACTIVE_NONE 0
#define ACTIVE_PREVIEW 1
#define ACTIVE_PROGRAM 2
#define ACTIVE_DOWNSTREAM_KEYER 3
#define ACTIVE_STREAMING 4
#define ACTIVE_RECORDING 5
#define ACTIVE_RECORDING_AND_STREAMING 6
#define ACTIVE_RECORDING_PAUSED 7

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("Exeldro");
OBS_MODULE_USE_DEFAULT_LOCALE("source-dock", "en-US")

QMainWindow *GetSourceWindowByTitle(const QString window_name);

static void frontend_save_load(obs_data_t *save_data, bool saving, void *)
{
	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (saving) {
		obs_data_t *obj = obs_data_create();
		obs_data_array_t *docks = obs_data_array_create();
		for (const auto &it : source_docks) {
			obs_data_t *dock = obs_data_create();
			if (!it->GetSelected()) {
				obs_data_set_string(dock, "source_name", obs_source_get_name(it->GetSource()));
			}
			obs_data_set_bool(dock, "selected", it->GetSelected());
			obs_data_set_string(dock, "title", QT_TO_UTF8(it->windowTitle()));
			obs_data_set_bool(dock, "hidden", it->parentWidget()->isHidden());
			obs_data_set_bool(dock, "preview", it->PreviewEnabled());
			obs_data_set_bool(dock, "volmeter", it->VolMeterEnabled());
			obs_data_set_bool(dock, "volcontrols", it->VolControlsEnabled());
			obs_data_set_bool(dock, "mediacontrols", it->MediaControlsEnabled());
			obs_data_set_bool(dock, "showtimedecimals", it->GetShowMs());
			obs_data_set_bool(dock, "showtimedremaining", it->GetShowTimeRemaining());
			obs_data_set_bool(dock, "switchscene", it->SwitchSceneEnabled());
			obs_data_set_bool(dock, "showactive", it->ShowActiveEnabled());
			obs_data_set_bool(dock, "sceneitems", it->SceneItemsEnabled());
			obs_data_set_bool(dock, "properties", it->PropertiesEnabled());
			obs_data_set_bool(dock, "filters", it->FiltersEnabled());
			obs_data_set_bool(dock, "textinput", it->TextInputEnabled());
			auto st = it->GetCustomTextInputStyle();
			if (st)
				obs_data_set_obj(dock, "textinputstyle", st);
			obs_data_set_string(dock, "geometry", it->parentWidget()->saveGeometry().toBase64().constData());
			obs_data_set_string(dock, "split", it->saveSplitState().toBase64().constData());
			auto *p = dynamic_cast<QMainWindow *>(it->parent()->parent());
			if (!p || p == main_window) {
				obs_data_set_string(dock, "window", "");
			} else {
				QString wt = p->windowTitle();
				auto t = wt.toUtf8();
				const char *wtc = t.constData();
				obs_data_set_string(dock, "window", wtc);
			}
			if (p)
				obs_data_set_int(dock, "dockarea", p->dockWidgetArea((QDockWidget *)it->parentWidget()));
			obs_data_set_bool(dock, "floating", ((QDockWidget *)it->parentWidget())->isFloating());
			obs_data_set_double(dock, "zoom", it->GetZoom());
			obs_data_set_double(dock, "scrollx", it->GetScrollX());
			obs_data_set_double(dock, "scrolly", it->GetScrollY());
			obs_data_set_bool(dock, "collapsed", it->IsCollapsed());
			obs_data_array_push_back(docks, dock);
			obs_data_release(dock);
		}
		obs_data_set_array(obj, "docks", docks);
		obs_data_array_release(docks);
		obs_data_array_t *windows = obs_data_array_create();
		for (const auto &it : source_windows) {
			if (it->isHidden())
				continue;
			obs_data_t *window = obs_data_create();
			QString wt = it->windowTitle();
			auto t = wt.toUtf8();
			const char *wtc = t.constData();
			obs_data_set_string(window, "name", wtc);
			obs_data_set_string(window, "geometry", it->saveGeometry().toBase64().constData());
			obs_data_array_push_back(windows, window);
			obs_data_release(window);
		}
		obs_data_set_array(obj, "windows", windows);
		obs_data_array_release(windows);
		obs_data_set_bool(obj, "corner_tl", main_window->corner(Qt::TopLeftCorner) == Qt::LeftDockWidgetArea);
		obs_data_set_bool(obj, "corner_tr", main_window->corner(Qt::TopRightCorner) == Qt::RightDockWidgetArea);
		obs_data_set_bool(obj, "corner_br", main_window->corner(Qt::BottomRightCorner) == Qt::RightDockWidgetArea);
		obs_data_set_bool(obj, "corner_bl", main_window->corner(Qt::BottomLeftCorner) == Qt::LeftDockWidgetArea);
		obs_data_set_obj(save_data, "source-dock", obj);

		obs_data_release(obj);
	} else {
		for (const auto &it : source_docks) {
			it->close();
			it->deleteLater();
		}
		source_docks.clear();

		obs_data_t *obj = obs_data_get_obj(save_data, "source-dock");
		if (obj) {
			main_window->setCorner(Qt::TopLeftCorner, obs_data_get_bool(obj, "corner_tl") ? Qt::LeftDockWidgetArea
												      : Qt::TopDockWidgetArea);
			main_window->setCorner(Qt::TopRightCorner, obs_data_get_bool(obj, "corner_tr") ? Qt::RightDockWidgetArea
												       : Qt::TopDockWidgetArea);
			main_window->setCorner(Qt::BottomRightCorner, obs_data_get_bool(obj, "corner_br")
									      ? Qt::RightDockWidgetArea
									      : Qt::BottomDockWidgetArea);
			main_window->setCorner(Qt::BottomLeftCorner, obs_data_get_bool(obj, "corner_bl")
									     ? Qt::LeftDockWidgetArea
									     : Qt::BottomDockWidgetArea);
			obs_frontend_push_ui_translation(obs_module_get_string);
			obs_data_array_t *docks = obs_data_get_array(obj, "docks");
			if (docks) {
				size_t count = obs_data_array_count(docks);
				for (size_t i = 0; i < count; i++) {
					obs_data_t *dock = obs_data_array_item(docks, i);
					obs_source_t *s = nullptr;
					QString source_name;
					if (!obs_data_get_bool(dock, "selected")) {
						s = obs_get_source_by_name(obs_data_get_string(dock, "source_name"));
						if (!s) {
							obs_data_release(dock);
							continue;
						}
					}

					const auto windowName = QT_UTF8(obs_data_get_string(dock, "window"));
					auto window = GetSourceWindowByTitle(windowName);
					if (window == nullptr)
						window = main_window;
					SourceDock *tmp;
					auto title = obs_data_get_string(dock, "title");
					if (!title || !strlen(title)) {
						if (s)
							title = obs_source_get_name(s);

						tmp = new SourceDock(title, s == nullptr, window);
						tmp->SetSource(s);
						tmp->EnablePreview();
						tmp->EnableVolMeter();
						tmp->EnableVolControls();
						tmp->EnableMediaControls();
						tmp->EnableSwitchScene();
						tmp->EnableShowActive();
					} else {
						tmp = new SourceDock(title, s == nullptr, window);
						tmp->SetSource(s);
					}

					if (obs_data_get_bool(dock, "preview"))
						tmp->EnablePreview();

					if (obs_data_get_bool(dock, "volmeter"))
						tmp->EnableVolMeter();
					if (obs_data_get_bool(dock, "volcontrols"))
						tmp->EnableVolControls();
					tmp->SetShowMs(obs_data_get_bool(dock, "showtimedecimals"));
					tmp->SetShowTimeRemaining(obs_data_get_bool(dock, "showtimedremaining"));
					if (obs_data_get_bool(dock, "mediacontrols"))
						tmp->EnableMediaControls();
					if (obs_data_get_bool(dock, "switchscene"))
						tmp->EnableSwitchScene();
					if (obs_data_get_bool(dock, "showactive"))
						tmp->EnableShowActive();
					if (obs_data_get_bool(dock, "properties"))
						tmp->EnableProperties();
					if (obs_data_get_bool(dock, "filters"))
						tmp->EnableFilters();
					if (obs_data_get_bool(dock, "sceneitems"))
						tmp->EnableSceneItems();
					if (obs_data_get_bool(dock, "textinput"))
						tmp->EnableTextInput();
					auto st = obs_data_get_obj(dock, "textinputstyle");
					tmp->SetCustomTextInputStyle(st);
					obs_data_release(st);

					if (!obs_frontend_add_dock_by_id(title, title, tmp)) {
						delete tmp;
						continue;
					}
					source_docks.push_back(tmp);
					tmp->SetupDockCollapse();
					const auto d = static_cast<QDockWidget *>(tmp->parentWidget());

					if (obs_data_get_bool(dock, "hidden"))
						d->hide();
					else
						d->show();
					obs_source_release(s);

					const auto dockarea = static_cast<Qt::DockWidgetArea>(obs_data_get_int(dock, "dockarea"));
					if (dockarea != window->dockWidgetArea(d))
						window->addDockWidget(dockarea, d);

					const auto floating = obs_data_get_bool(dock, "floating");
					if (d->isFloating() != floating)
						d->setFloating(floating);

					const char *geometry = obs_data_get_string(dock, "geometry");
					if (geometry && strlen(geometry))
						d->restoreGeometry(QByteArray::fromBase64(QByteArray(geometry)));
					const char *split = obs_data_get_string(dock, "split");
					if (split && strlen(split))
						tmp->restoreSplitState(QByteArray::fromBase64(QByteArray(split)));

					tmp->SetZoom(obs_data_get_double(dock, "zoom"));
					tmp->SetScrollX(obs_data_get_double(dock, "scrollx"));
					tmp->SetScrollY(obs_data_get_double(dock, "scrolly"));
					if (obs_data_get_bool(dock, "collapsed"))
						tmp->SetCollapsed(true);
					obs_data_release(dock);
				}
				obs_data_array_release(docks);
			}
			obs_data_array_t *windows = obs_data_get_array(obj, "windows");
			if (windows) {
				size_t count = obs_data_array_count(windows);
				for (size_t i = 0; i < count; i++) {
					obs_data_t *window = obs_data_array_item(windows, i);
					auto mainWindow = GetSourceWindowByTitle(QT_UTF8(obs_data_get_string(window, "name")));
					if (mainWindow) {
						const char *geometry = obs_data_get_string(window, "geometry");
						if (geometry && strlen(geometry))
							mainWindow->restoreGeometry(QByteArray::fromBase64(QByteArray(geometry)));
					}
					obs_data_release(window);
				}
				obs_data_array_release(windows);
			}
			obs_frontend_pop_ui_translation();
			obs_data_release(obj);
		}
	}
}

static void item_select(void *p, calldata_t *calldata)
{
	UNUSED_PARAMETER(p);
	auto item = (obs_sceneitem_t *)calldata_ptr(calldata, "item");
	auto source = obs_sceneitem_get_source(item);
	for (const auto &it : source_docks) {
		if (!it->GetSelected())
			continue;
		it->SetSource(source);
	}
}

obs_source_t *previous_scene = nullptr;

bool get_selected_source(obs_scene_t *obs_scene, obs_sceneitem_t *item, void *p)
{
	UNUSED_PARAMETER(obs_scene);
	if (!obs_sceneitem_selected(item))
		return true;
	auto source = obs_sceneitem_get_source(item);
	*(obs_source_t **)p = source;
	return false;
}

void update_selected_source()
{
	if (!previous_scene)
		return;
	auto scene = obs_scene_from_source(previous_scene);
	obs_source_t *selected_source = nullptr;
	obs_scene_enum_items(scene, get_selected_source, &selected_source);
	if (!selected_source)
		return;
	for (const auto &it : source_docks) {
		if (!it->GetSelected())
			continue;
		it->SetSource(selected_source);
	}
}

void set_previous_scene_empty(void *p, calldata_t *calldata)
{
	UNUSED_PARAMETER(p);
	UNUSED_PARAMETER(calldata);
	if (!previous_scene)
		return;
	auto sh = obs_source_get_signal_handler(previous_scene);
	if (sh) {
		signal_handler_disconnect(sh, "item_select", item_select, nullptr);
		signal_handler_disconnect(sh, "remove", set_previous_scene_empty, nullptr);
		signal_handler_disconnect(sh, "destroy", set_previous_scene_empty, nullptr);
	}
	previous_scene = nullptr;
}

void update_active(void *param)
{
	UNUSED_PARAMETER(param);
	std::map<obs_source_t *, int> source_active;
	for (const auto &it : source_docks) {
		if (it->ShowActiveEnabled())
			source_active[it->GetSource()] = ACTIVE_NONE;
	}
	if (source_active.empty())
		return;
	auto *preview = obs_frontend_get_current_preview_scene();
	if (preview) {
		for (auto &i : source_active) {
			if (i.first == preview) {
				i.second = ACTIVE_PREVIEW;
				break;
			}
		}
		obs_source_enum_active_tree(
			preview,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = static_cast<std::map<obs_source_t *, int> *>(param);

				for (auto &i : *m) {

					if (i.first == child) {
						i.second = ACTIVE_PREVIEW;
						break;
					}
				}
			},
			&source_active);
		obs_source_release(preview);
	}
	for (uint32_t channel = 1; channel < MAX_CHANNELS; channel++) {
		auto dsk = obs_get_output_source(channel);
		if (!dsk)
			continue;
		const char *scene_name = obs_source_get_name(dsk);
		for (auto &i : source_active) {
			auto *sn = obs_source_get_name(i.first);
			if (strcmp(sn, scene_name) == 0) {
				i.second = ACTIVE_DOWNSTREAM_KEYER;
				break;
			}
		}
		obs_source_enum_active_tree(
			dsk,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = static_cast<std::map<obs_source_t *, int> *>(param);
				const char *child_name = obs_source_get_name(child);
				if (!child_name || strlen(child_name) == 0)
					return;
				for (auto &i : *m) {
					auto *sn = obs_source_get_name(i.first);
					if (strcmp(sn, child_name) == 0) {
						i.second = ACTIVE_DOWNSTREAM_KEYER;
						break;
					}
				}
			},
			&source_active);

		obs_source_release(dsk);
	}
	if (auto *program = obs_frontend_get_current_scene()) {
		const char *scene_name = obs_source_get_name(program);
		for (auto &i : source_active) {
			auto *sn = obs_source_get_name(i.first);
			if (strcmp(sn, scene_name) == 0) {
				i.second = ACTIVE_PROGRAM;
				break;
			}
		}
		obs_source_enum_active_tree(
			program,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = static_cast<std::map<obs_source_t *, int> *>(param);
				const char *child_name = obs_source_get_name(child);
				if (!child_name || strlen(child_name) == 0)
					return;
				for (auto &i : *m) {
					auto *sn = obs_source_get_name(i.first);
					if (strcmp(sn, child_name) == 0) {
						i.second = ACTIVE_PROGRAM;
						break;
					}
				}
			},
			&source_active);
		obs_source_release(program);
	}
	for (const auto &it : source_docks) {
		int active = source_active[it->GetSource().Get()];
		if (active == ACTIVE_PROGRAM) {
			if (obs_frontend_streaming_active()) {
				if (obs_frontend_recording_active() && !obs_frontend_recording_paused()) {
					active = ACTIVE_RECORDING_AND_STREAMING;
				} else {
					active = ACTIVE_STREAMING;
				}
			} else if (obs_frontend_recording_active()) {
				if (obs_frontend_recording_paused()) {
					active = ACTIVE_RECORDING_PAUSED;
				} else {
					active = ACTIVE_RECORDING;
				}
			}
		}
		QMetaObject::invokeMethod(it, "SetActive", Qt::QueuedConnection, Q_ARG(int, active));
		//it->SetActive(source_active[it->GetSource().Get()]);
	}
}

static void frontend_event(enum obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || event == OBS_FRONTEND_EVENT_EXIT) {
		set_previous_scene_empty(nullptr, nullptr);
		for (const auto &it : source_docks) {
			obs_frontend_remove_dock(it->objectName().toUtf8().constData());
		}
		source_docks.clear();
		for (const auto &it : source_windows) {
			it->close();
			delete (it);
		}
		source_windows.clear();
	} else if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED || event == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED ||
		   event == OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED || event == OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED) {
		if (previous_scene) {
			set_previous_scene_empty(nullptr, nullptr);
		}
		auto *preview = obs_frontend_get_current_preview_scene();
		if (preview) {
			auto sh = obs_source_get_signal_handler(preview);
			if (sh) {
				previous_scene = preview;
				signal_handler_connect(sh, "item_select", item_select, nullptr);
				signal_handler_connect(sh, "remove", set_previous_scene_empty, nullptr);
				signal_handler_connect(sh, "destroy", set_previous_scene_empty, nullptr);
			}
			obs_source_release(preview);
		} else {
			auto scene = obs_frontend_get_current_scene();
			if (scene) {
				auto sh = obs_source_get_signal_handler(scene);
				if (sh) {
					previous_scene = scene;
					signal_handler_connect(sh, "item_select", item_select, nullptr);
					signal_handler_connect(sh, "remove", set_previous_scene_empty, nullptr);
					signal_handler_connect(sh, "destroy", set_previous_scene_empty, nullptr);
				}
				obs_source_release(scene);
			}
		}
		update_selected_source();

		obs_queue_task(obs_in_task_thread(OBS_TASK_GRAPHICS) ? OBS_TASK_UI : OBS_TASK_GRAPHICS, update_active, nullptr,
			       false);
	} else if (event == OBS_FRONTEND_EVENT_STREAMING_STARTING || event == OBS_FRONTEND_EVENT_STREAMING_STARTED ||
		   event == OBS_FRONTEND_EVENT_STREAMING_STOPPING || event == OBS_FRONTEND_EVENT_STREAMING_STOPPED ||
		   event == OBS_FRONTEND_EVENT_RECORDING_STARTING || event == OBS_FRONTEND_EVENT_RECORDING_STARTED ||
		   event == OBS_FRONTEND_EVENT_RECORDING_STOPPING || event == OBS_FRONTEND_EVENT_RECORDING_STOPPED ||
		   event == OBS_FRONTEND_EVENT_RECORDING_PAUSED || event == OBS_FRONTEND_EVENT_RECORDING_UNPAUSED) {
		obs_queue_task(obs_in_task_thread(OBS_TASK_GRAPHICS) ? OBS_TASK_UI : OBS_TASK_GRAPHICS, update_active, nullptr,
			       false);
	}
}

static void source_remove(void *data, calldata_t *call_data)
{
	UNUSED_PARAMETER(data);
	obs_source_t *source = static_cast<obs_source_t *>(calldata_ptr(call_data, "source"));
	for (auto it = source_docks.begin(); it != source_docks.end();) {
		if ((*it)->GetSource().Get() == source) {
			obs_frontend_remove_dock((*it)->objectName().toUtf8().constData());
			it = source_docks.erase(it);
		} else {
			++it;
		}
	}
}

bool obs_module_load()
{
	blog(LOG_INFO, "[Source Dock] loaded version %s", PROJECT_VERSION);

	obs_frontend_add_save_callback(frontend_save_load, nullptr);
	obs_frontend_add_event_callback(frontend_event, nullptr);
	signal_handler_connect(obs_get_signal_handler(), "source_remove", source_remove, nullptr);

	const auto action = static_cast<QAction *>(obs_frontend_add_tools_menu_qaction(obs_module_text("SourceDock")));

	auto cb = [] {
		obs_frontend_push_ui_translation(obs_module_get_string);

		const auto sdsd = new SourceDockSettingsDialog(static_cast<QMainWindow *>(obs_frontend_get_main_window()));
		sdsd->show();
		sdsd->setAttribute(Qt::WA_DeleteOnClose, true);
		obs_frontend_pop_ui_translation();
	};

	QAction::connect(action, &QAction::triggered, cb);
	return true;
}

void obs_module_unload()
{
	obs_frontend_remove_save_callback(frontend_save_load, nullptr);
	obs_frontend_remove_event_callback(frontend_event, nullptr);
	signal_handler_disconnect(obs_get_signal_handler(), "source_remove", source_remove, nullptr);
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("SourceDock");
}

#define LOG_OFFSET_DB 6.0f
#define LOG_RANGE_DB 96.0f
/* equals -log10f(LOG_OFFSET_DB) */
#define LOG_OFFSET_VAL -0.77815125038364363f
/* equals -log10f(-LOG_RANGE_DB + LOG_OFFSET_DB) */
#define LOG_RANGE_VAL -2.00860017176191756f

SourceDock::SourceDock(QString name, bool selected_, QWidget *parent)
	: QSplitter(parent),
	  eventFilter(BuildEventFilter()),
	  selected(selected_)
{

	setWindowTitle(name);
	setObjectName(name);

	setOrientation(Qt::Vertical);
	setChildrenCollapsible(false);
}

SourceDock::~SourceDock()
{
	DisableFilters();
	DisableProperties();
	DisableSceneItems();
	DisableShowActive();
	DisableVolMeter();
	DisableVolControls();
	DisableMediaControls();
	DisablePreview();
	obs_data_release(textInputCustomStyle);
}

// --- Title bar: right-click to collapse ---

void SourceDock::SetupDockCollapse()
{
	QTimer::singleShot(150, this, [this]() {
		QDockWidget *dockWidget = qobject_cast<QDockWidget *>(parentWidget());
		if (!dockWidget)
			return;

		auto *customTitleBar = new QWidget;
		customTitleBar->setObjectName(QStringLiteral("dockTitleBar"));
		customTitleBar->setFixedHeight(26);
		customTitleBar->setStyleSheet(
			"QWidget#dockTitleBar {"
			"  background-color: #2d2d2d;"
			"  border-bottom: 1px solid #444444;"
			"}"
		);

		buildExpandedContent(customTitleBar, dockWidget);

		customTitleBar->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(customTitleBar, &QWidget::customContextMenuRequested,
			this, &SourceDock::ToggleCollapse);

		dockWidget->setTitleBarWidget(customTitleBar);
		titleBarWidget = customTitleBar;

		if (collapsed)
			UpdateCollapseState();
	});
}

void SourceDock::buildExpandedContent(QWidget *titleBar, QDockWidget *dockWidget)
{
	if (titleBar->layout()) {
		QLayoutItem *item;
		while ((item = titleBar->layout()->takeAt(0)) != nullptr) {
			if (item->widget()) {
				item->widget()->setParent(nullptr);
				delete item->widget();
			}
			delete item;
		}
		delete titleBar->layout();
	}

	titleBar->setFixedHeight(26);
	titleBar->setMaximumWidth(16777215);
	titleBar->setStyleSheet(
		"QWidget#dockTitleBar { background-color: #2d2d2d; border-bottom: 1px solid #444444; }"
	);

	auto *lay = new QHBoxLayout(titleBar);
	lay->setContentsMargins(6, 2, 4, 2);
	lay->setSpacing(2);

	titleLabel = new QLabel;
	titleLabel->setObjectName(QStringLiteral("dockTitleLabel"));
	titleLabel->setStyleSheet("color: #dddddd; font-size: 11px; font-weight: bold; background: none;");
	titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	titleLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	if (source)
		titleLabel->setText(QString::fromUtf8(obs_source_get_name(source)));
	else
		titleLabel->setText(windowTitle());

	undockButton = new QPushButton;
	undockButton->setObjectName(QStringLiteral("undockButton"));
	undockButton->setFixedSize(20, 20);
	undockButton->setFlat(true);
	undockButton->setText(QString::fromUtf8("\u25A0"));
	undockButton->setToolTip(QString::fromUtf8("Desacoplar"));
	undockButton->setStyleSheet(
		"QPushButton { background: none; color: #999999; border: none; font-size: 12px; }"
		"QPushButton:hover { color: #ffffff; }"
	);
	connect(undockButton, &QAbstractButton::clicked, [dockWidget]() {
		dockWidget->setFloating(!dockWidget->isFloating());
	});

	closeButton = new QPushButton;
	closeButton->setObjectName(QStringLiteral("closeButton"));
	closeButton->setFixedSize(20, 20);
	closeButton->setFlat(true);
	closeButton->setText(QString::fromUtf8("\u2715"));
	closeButton->setToolTip(QString::fromUtf8("Cerrar"));
	closeButton->setStyleSheet(
		"QPushButton { background: none; color: #999999; border: none; font-size: 12px; }"
		"QPushButton:hover { color: #ff5555; }"
	);
	connect(closeButton, &QAbstractButton::clicked, [dockWidget]() {
		dockWidget->close();
	});

	lay->addWidget(titleLabel);
	lay->addWidget(undockButton);
	lay->addWidget(closeButton);
}

void SourceDock::UpdateCollapseState()
{
	QDockWidget *dockWidget = qobject_cast<QDockWidget *>(parentWidget());
	if (!dockWidget)
		return;

	if (!titleBarWidget)
		return;

	if (collapsed) {
		// Clear title bar content
		if (titleBarWidget->layout()) {
			QLayoutItem *item;
			while ((item = titleBarWidget->layout()->takeAt(0)) != nullptr) {
				if (item->widget()) {
					item->widget()->setParent(nullptr);
					delete item->widget();
				}
				delete item;
			}
			delete titleBarWidget->layout();
		}

		// Restyle as collapsed bar with full height for vertical text
		titleBarWidget->setMaximumHeight(16777215);
		titleBarWidget->setMinimumHeight(0);
		titleBarWidget->setStyleSheet("background-color: #3a6ea5;");

		// Add vertical text
		QString name = source ? QString::fromUtf8(obs_source_get_name(source)) : windowTitle();
		QString verticalHtml;
		for (int i = name.length() - 1; i >= 0; i--) {
			verticalHtml += QString(name[i]).toHtmlEscaped();
			if (i > 0) verticalHtml += "<br>";
		}

		auto *nameLabel = new QLabel(titleBarWidget);
		nameLabel->setStyleSheet("color: #ffffff; font-size: 9px; font-weight: bold; background: none; border: none; padding: 0px; margin: 0px;");
		nameLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
		nameLabel->setText(verticalHtml);

		auto *vlay = new QVBoxLayout(titleBarWidget);
		vlay->setContentsMargins(0, 0, 0, 0);
		vlay->setSpacing(0);
		vlay->addWidget(nameLabel);

		// Hide splitter children
		for (int i = 0; i < count(); i++)
			widget(i)->hide();

		dockWidget->setMinimumWidth(30);
		dockWidget->setMaximumWidth(30);

	} else {
		buildExpandedContent(titleBarWidget, dockWidget);

		// Show splitter children
		for (int i = 0; i < count(); i++)
			widget(i)->show();

		dockWidget->setMinimumWidth(200);
		dockWidget->setMaximumWidth(16777215);
	}
}

void SourceDock::SetCollapsed(bool collapse)
{
	if (collapsed == collapse)
		return;
	collapsed = collapse;
	UpdateCollapseState();
}

void SourceDock::ToggleCollapse()
{
	collapsed = !collapsed;
	UpdateCollapseState();
}

static inline void GetScaleAndCenterPos(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float &scale)
{
	int newCX, newCY;

	const double windowAspect = double(windowCX) / double(windowCY);
	const double baseAspect = double(baseCX) / double(baseCY);

	if (windowAspect > baseAspect) {
		scale = float(windowCY) / float(baseCY);
		newCX = int(double(windowCY) * baseAspect);
		newCY = windowCY;
	} else {
		scale = float(windowCX) / float(baseCX);
		newCX = windowCX;
		newCY = int(float(windowCX) / baseAspect);
	}

	x = windowCX / 2 - newCX / 2;
	y = windowCY / 2 - newCY / 2;
}

void SourceDock::DrawPreview(void *data, uint32_t cx, uint32_t cy)
{
	SourceDock *window = static_cast<SourceDock *>(data);

	if (!window->source)
		return;

	uint32_t sourceCX = obs_source_get_width(window->source);
	if (sourceCX <= 0)
		sourceCX = 1;
	uint32_t sourceCY = obs_source_get_height(window->source);
	if (sourceCY <= 0)
		sourceCY = 1;

	int x, y;
	float scale;

	GetScaleAndCenterPos(sourceCX, sourceCY, cx, cy, x, y, scale);
	auto newCX = scale * float(sourceCX);
	auto newCY = scale * float(sourceCY);

	auto extraCx = (window->zoom - 1.0f) * newCX;
	auto extraCy = (window->zoom - 1.0f) * newCY;
	int newCx = newCX * window->zoom;
	int newCy = newCY * window->zoom;
	x -= extraCx * window->scrollX;
	y -= extraCy * window->scrollY;
	gs_viewport_push();
	gs_projection_push();
	const bool previous = gs_set_linear_srgb(true);

	gs_ortho(0.0f, float(sourceCX), 0.0f, float(sourceCY), -100.0f, 100.0f);
	gs_set_viewport(x, y, newCx, newCy);
	obs_source_video_render(window->source);

	gs_set_linear_srgb(previous);
	gs_projection_pop();
	gs_viewport_pop();
}

void SourceDock::OBSVolumeLevel(void *data, const float magnitude[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
				const float inputPeak[MAX_AUDIO_CHANNELS])
{
	SourceDock *sourceDock = static_cast<SourceDock *>(data);
	if (sourceDock->volMeter)
		sourceDock->volMeter->setLevels(magnitude, peak, inputPeak);
}

void SourceDock::OBSVolume(void *data, calldata_t *call_data)
{
	obs_source_t *source;
	calldata_get_ptr(call_data, "source", &source);
	double volume;
	calldata_get_float(call_data, "volume", &volume);
	SourceDock *sourceDock = static_cast<SourceDock *>(data);
	QMetaObject::invokeMethod(sourceDock, "SetOutputVolume", Qt::QueuedConnection, Q_ARG(double, volume));
}

void SourceDock::OBSMute(void *data, calldata_t *call_data)
{
	obs_source_t *source;
	calldata_get_ptr(call_data, "source", &source);
	bool muted = calldata_bool(call_data, "muted");
	SourceDock *sourceDock = static_cast<SourceDock *>(data);
	QMetaObject::invokeMethod(sourceDock, "SetMute", Qt::QueuedConnection, Q_ARG(bool, muted));
}

void SourceDock::OBSActiveChanged(void *data, calldata_t *call_data)
{
	UNUSED_PARAMETER(call_data);
	SourceDock *sourceDock = static_cast<SourceDock *>(data);
	QMetaObject::invokeMethod(sourceDock, "ActiveChanged", Qt::QueuedConnection);
}

void SourceDock::LockVolumeControl(bool lock)
{
	slider->setEnabled(!lock);
	mute->setEnabled(!lock);
}

void SourceDock::MuteVolumeControl(bool mute)
{
	if (source && obs_source_muted(source) != mute)
		obs_source_set_muted(source, mute);
}

void SourceDock::SetOutputVolume(double volume)
{
	float db = obs_mul_to_db(volume);
	float def;
	if (db >= 0.0f)
		def = 1.0f;
	else if (db <= -96.0f)
		def = 0.0f;
	else
		def = (-log10f(-db + LOG_OFFSET_DB) - LOG_RANGE_VAL) / (LOG_OFFSET_VAL - LOG_RANGE_VAL);

	int val = def * 10000.0;
	slider->setValue(val);
}

void SourceDock::SetMute(bool muted)
{
	mute->setChecked(muted);
}

void SourceDock::ActiveChanged()
{
	int active = ACTIVE_NONE;

	if (auto *preview = obs_frontend_get_current_preview_scene()) {
		if (source == preview) {
			active = ACTIVE_PREVIEW;
		}
		std::pair<obs_source_t *, int> t = std::pair<obs_source_t *, int>(source, active);
		obs_source_enum_active_tree(
			preview,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = (std::pair<obs_source_t *, int> *)param;
				if (m->first == child) {
					m->second = ACTIVE_PREVIEW;
				}
			},
			&t);
		active = t.second;
		obs_source_release(preview);
	}
	for (uint32_t channel = 1; channel < MAX_CHANNELS; channel++) {
		auto dsk = obs_get_output_source(channel);
		if (!dsk)
			continue;
		const char *scene_name = obs_source_get_name(dsk);

		auto *sn = obs_source_get_name(source);
		if (strcmp(sn, scene_name) == 0) {
			active = ACTIVE_DOWNSTREAM_KEYER;
		}
		std::pair<obs_source_t *, int> t = std::pair<obs_source_t *, int>(source, active);
		obs_source_enum_active_tree(
			dsk,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = (std::pair<obs_source_t *, int> *)param;
				const char *child_name = obs_source_get_name(child);
				if (!child_name || strlen(child_name) == 0)
					return;

				auto *sn = obs_source_get_name(m->first);
				if (strcmp(sn, child_name) == 0) {
					m->second = ACTIVE_DOWNSTREAM_KEYER;
				}
			},
			&t);
		active = t.second;

		obs_source_release(dsk);
	}
	if (auto *program = obs_frontend_get_current_scene()) {
		const char *scene_name = obs_source_get_name(program);
		auto *sn = obs_source_get_name(source);
		if (strcmp(sn, scene_name) == 0) {
			active = ACTIVE_PROGRAM;
		}
		std::pair<obs_source_t *, int> t = std::pair<obs_source_t *, int>(source, active);
		obs_source_enum_active_tree(
			program,
			[](obs_source_t *parent, obs_source_t *child, void *param) {
				UNUSED_PARAMETER(parent);
				auto m = (std::pair<obs_source_t *, int> *)param;
				const char *child_name = obs_source_get_name(child);
				if (!child_name || strlen(child_name) == 0)
					return;

				auto *sn = obs_source_get_name(m->first);
				if (strcmp(sn, child_name) == 0) {
					m->second = ACTIVE_PROGRAM;
				}
			},
			&t);
		active = t.second;
		obs_source_release(program);
	}
	if (active == ACTIVE_PROGRAM) {
		if (obs_frontend_streaming_active()) {
			if (obs_frontend_recording_active() && !obs_frontend_recording_paused()) {
				active = ACTIVE_RECORDING_AND_STREAMING;
			} else {
				active = ACTIVE_STREAMING;
			}
		} else if (obs_frontend_recording_active()) {
			if (obs_frontend_recording_paused()) {
				active = ACTIVE_RECORDING_PAUSED;
			} else {
				active = ACTIVE_RECORDING;
			}
		}
	}
	SetActive(active);
}

void SourceDock::SetActive(int active)
{
	if (activeFrame) {
		if (active == ACTIVE_STREAMING) {
			activeFrame->setStyleSheet("QFrame{background-color: #00FFFF;}"); // cyan
		} else if (active == ACTIVE_RECORDING_AND_STREAMING) {
			activeFrame->setStyleSheet("QFrame{background-color: #FF00FF;}"); // magenta
		} else if (active == ACTIVE_RECORDING) {
			activeFrame->setStyleSheet("QFrame{background-color: #FF0000;}"); // red
		} else if (active == ACTIVE_RECORDING_PAUSED) {
			activeFrame->setStyleSheet("QFrame{background-color: #FFFF00;}"); // yellow
		} else if (active == ACTIVE_PROGRAM) {
			if (obs_frontend_preview_program_mode_active()) {
				activeFrame->setStyleSheet("QFrame{background-color: #FFA500;}"); // orange
			} else {
				activeFrame->setStyleSheet("QFrame{background-color: #00FF00;}"); // green
			}
		} else if (active == ACTIVE_PREVIEW) {
			activeFrame->setStyleSheet("QFrame{background-color: #00FF00;}"); // green
		} else if (active == ACTIVE_DOWNSTREAM_KEYER) {
			activeFrame->setStyleSheet("QFrame{background-color: #FFA500;}"); // orange
		} else {
			activeFrame->setStyleSheet("");
		}
	}
	if (activeLabel) {
		if (active == ACTIVE_STREAMING) {
			activeLabel->setProperty("themeID", "error");
			activeLabel->setProperty("class", "text-danger");
			activeLabel->setText(QT_UTF8(obs_module_text("Streaming")));
		} else if (active == ACTIVE_RECORDING) {
			activeLabel->setProperty("themeID", "error");
			activeLabel->setProperty("class", "text-danger");
			activeLabel->setText(QT_UTF8(obs_module_text("Recording")));
		} else if (active == ACTIVE_RECORDING_AND_STREAMING) {
			activeLabel->setProperty("themeID", "error");
			activeLabel->setProperty("class", "text-danger");
			activeLabel->setText(QT_UTF8(obs_module_text("StreamingAndRecording")));
		} else if (active == ACTIVE_RECORDING_PAUSED) {
			activeLabel->setProperty("themeID", "warning");
			activeLabel->setProperty("class", "text-warning");
			activeLabel->setText(QT_UTF8(obs_module_text("RecordingPaused")));
		} else if (active == ACTIVE_PROGRAM) {
			activeLabel->setProperty("themeID", obs_frontend_preview_program_mode_active() ? "error" : "good");
			activeLabel->setProperty("class",
						 obs_frontend_preview_program_mode_active() ? "text-danger" : "text-success");
			activeLabel->setText(QT_UTF8(obs_module_text("Active")));
		} else if (active == ACTIVE_PREVIEW) {
			activeLabel->setProperty("themeID", "good");
			activeLabel->setProperty("class", "text-success");
			activeLabel->setText(QT_UTF8(obs_module_text("Preview")));
		} else if (active == ACTIVE_DOWNSTREAM_KEYER) {
			activeLabel->setProperty("themeID", "warning");
			activeLabel->setProperty("class", "text-warning");
			activeLabel->setText(QT_UTF8(obs_module_text("DownstreamKeyer")));
		} else {
			activeLabel->setText(QT_UTF8(obs_module_text("NotActive")));
			activeLabel->setProperty("themeID", "");
			activeLabel->setProperty("class", "");
		}

		/* force style sheet recalculation */
		QString qss = activeLabel->styleSheet();
		activeLabel->setStyleSheet("/* */");
		activeLabel->setStyleSheet(qss);
	}
}

void SourceDock::SliderChanged(int vol)
{
	float def = (float)vol / 10000.0f;
	float db;
	if (def >= 1.0f)
		db = 0.0f;
	else if (def <= 0.0f)
		db = -INFINITY;
	else
		db = -(LOG_RANGE_DB + LOG_OFFSET_DB) * powf((LOG_RANGE_DB + LOG_OFFSET_DB) / LOG_OFFSET_DB, -def) + LOG_OFFSET_DB;
	const float mul = obs_db_to_mul(db);
	if (source)
		obs_source_set_volume(source, mul);
}

bool SourceDock::GetSourceRelativeXY(int mouseX, int mouseY, int &relX, int &relY)
{
	float pixelRatio = devicePixelRatioF();

	int mouseXscaled = (int)roundf(mouseX * pixelRatio);
	int mouseYscaled = (int)roundf(mouseY * pixelRatio);

	QSize size = preview->size() * preview->devicePixelRatioF();

	uint32_t sourceCX = source ? obs_source_get_width(source) : 1;
	if (sourceCX <= 0)
		sourceCX = 1;
	uint32_t sourceCY = source ? obs_source_get_height(source) : 1;
	if (sourceCY <= 0)
		sourceCY = 1;

	int x, y;
	float scale;

	GetScaleAndCenterPos(sourceCX, sourceCY, size.width(), size.height(), x, y, scale);

	auto newCX = scale * float(sourceCX);
	auto newCY = scale * float(sourceCY);

	auto extraCx = (zoom - 1.0f) * newCX;
	auto extraCy = (zoom - 1.0f) * newCY;

	scale *= zoom;

	if (x > 0) {
		relX = int(float(mouseXscaled - x + extraCx * scrollX) / scale);
		relY = int(float(mouseYscaled + extraCy * scrollY) / scale);
	} else {
		relX = int(float(mouseXscaled + extraCx * scrollX) / scale);
		relY = int(float(mouseYscaled - y + extraCy * scrollY) / scale);
	}

	// Confirm mouse is inside the source
	if (relX < 0 || relX > int(sourceCX))
		return false;
	if (relY < 0 || relY > int(sourceCY))
		return false;

	return true;
}

OBSEventFilter *SourceDock::BuildEventFilter()
{
	return new OBSEventFilter([this](QObject *obj, QEvent *event) {
		UNUSED_PARAMETER(obj);

		switch (event->type()) {
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
			return this->HandleMouseClickEvent(static_cast<QMouseEvent *>(event));
		case QEvent::MouseMove:
		case QEvent::Enter:
		case QEvent::Leave:
			return this->HandleMouseMoveEvent(static_cast<QMouseEvent *>(event));

		case QEvent::Wheel:
			return this->HandleMouseWheelEvent(static_cast<QWheelEvent *>(event));
		case QEvent::FocusIn:
		case QEvent::FocusOut:
			return this->HandleFocusEvent(static_cast<QFocusEvent *>(event));
		case QEvent::KeyPress:
		case QEvent::KeyRelease:
			return this->HandleKeyEvent(static_cast<QKeyEvent *>(event));
		default:
			return false;
		}
	});
}

static int TranslateQtKeyboardEventModifiers(QInputEvent *event, bool mouseEvent)
{
	int obsModifiers = INTERACT_NONE;

	if (event->modifiers().testFlag(Qt::ShiftModifier))
		obsModifiers |= INTERACT_SHIFT_KEY;
	if (event->modifiers().testFlag(Qt::AltModifier))
		obsModifiers |= INTERACT_ALT_KEY;
#ifdef __APPLE__
	// Mac: Meta = Control, Control = Command
	if (event->modifiers().testFlag(Qt::ControlModifier))
		obsModifiers |= INTERACT_COMMAND_KEY;
	if (event->modifiers().testFlag(Qt::MetaModifier))
		obsModifiers |= INTERACT_CONTROL_KEY;
#else
	// Handle windows key? Can a browser even trap that key?
	if (event->modifiers().testFlag(Qt::ControlModifier))
		obsModifiers |= INTERACT_CONTROL_KEY;
#endif

	if (!mouseEvent) {
		if (event->modifiers().testFlag(Qt::KeypadModifier))
			obsModifiers |= INTERACT_IS_KEY_PAD;
	}

	return obsModifiers;
}

static int TranslateQtMouseEventModifiers(QMouseEvent *event)
{
	int modifiers = TranslateQtKeyboardEventModifiers(event, true);

	if (event->buttons().testFlag(Qt::LeftButton))
		modifiers |= INTERACT_MOUSE_LEFT;
	if (event->buttons().testFlag(Qt::MiddleButton))
		modifiers |= INTERACT_MOUSE_MIDDLE;
	if (event->buttons().testFlag(Qt::RightButton))
		modifiers |= INTERACT_MOUSE_RIGHT;

	return modifiers;
}

static bool CloseFloat(float a, float b, float epsilon = 0.01)
{
	using std::abs;
	return abs(a - b) <= epsilon;
}

struct click_event {
	int32_t x;
	int32_t y;
	uint32_t modifiers;
	int32_t button;
	bool mouseUp;
	uint32_t clickCount;
};

static bool HandleSceneMouseClickEvent(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	auto click_event = static_cast<struct click_event *>(data);

	matrix4 transform;
	matrix4 invTransform;
	vec3 transformedPos;
	vec3 pos3;
	vec3 pos3_;

	vec3_set(&pos3, click_event->x, click_event->y, 0.0f);

	obs_sceneitem_get_box_transform(item, &transform);

	matrix4_inv(&invTransform, &transform);
	vec3_transform(&transformedPos, &pos3, &invTransform);
	vec3_transform(&pos3_, &transformedPos, &transform);

	if (click_event->mouseUp || (CloseFloat(pos3.x, pos3_.x) && CloseFloat(pos3.y, pos3_.y) && transformedPos.x >= 0.0f &&
				     transformedPos.x <= 1.0f && transformedPos.y >= 0.0f && transformedPos.y <= 1.0f)) {
		auto source = obs_sceneitem_get_source(item);
		obs_mouse_event mouseEvent{};
		mouseEvent.x = transformedPos.x * obs_source_get_base_width(source);
		mouseEvent.y = transformedPos.y * obs_source_get_base_height(source);
		mouseEvent.modifiers = click_event->modifiers;
		obs_source_send_mouse_click(source, &mouseEvent, click_event->button, click_event->mouseUp,
					    click_event->clickCount);
	}
	return true;
}

bool SourceDock::HandleMouseClickEvent(QMouseEvent *event)
{
	const bool mouseUp = event->type() == QEvent::MouseButtonRelease;
	if (!mouseUp && event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
		scrollingFromX = event->pos().x();
		scrollingFromY = event->pos().y();
	}
	uint32_t clickCount = 1;
	if (event->type() == QEvent::MouseButtonDblClick)
		clickCount = 2;

	struct obs_mouse_event mouseEvent = {};

	mouseEvent.modifiers = TranslateQtMouseEventModifiers(event);

	int32_t button = 0;

	switch (event->button()) {
	case Qt::LeftButton:
		button = MOUSE_LEFT;
		break;
	case Qt::MiddleButton:
		button = MOUSE_MIDDLE;
		break;
	case Qt::RightButton:
		button = MOUSE_RIGHT;
		break;
	default:
		blog(LOG_WARNING, "unknown button type %d", event->button());
		return false;
	}

	// Why doesn't this work?
	//if (event->flags().testFlag(Qt::MouseEventCreatedDoubleClick))
	//	clickCount = 2;

	const bool insideSource = GetSourceRelativeXY(event->pos().x(), event->pos().y(), mouseEvent.x, mouseEvent.y);

	if (source && (mouseUp || insideSource))
		obs_source_send_mouse_click(source, &mouseEvent, button, mouseUp, clickCount);

	if (switch_scene_enabled && obs_source_is_scene(source)) {
		if (mouseUp) {
			if (obs_frontend_preview_program_mode_active()) {
				obs_frontend_set_current_preview_scene(source);
			} else {
				obs_frontend_set_current_scene(source);
			}
		} else if (clickCount == 2 && obs_frontend_preview_program_mode_active()) {
			obs_frontend_set_current_scene(source);
		}
	} else {
		if (obs_scene_t *scene = obs_scene_from_source(source)) {
			if (mouseUp || insideSource) {
				click_event ce{mouseEvent.x, mouseEvent.y, mouseEvent.modifiers, button, mouseUp, clickCount};
				obs_scene_enum_items(scene, HandleSceneMouseClickEvent, &ce);
			}
		}
	}

	return true;
}

struct move_event {
	int32_t x;
	int32_t y;
	uint32_t modifiers;
	bool mouseLeave;
};

static bool HandleSceneMouseMoveEvent(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	auto move_event = static_cast<struct move_event *>(data);

	matrix4 transform{};
	matrix4 invTransform{};
	vec3 transformedPos{};
	vec3 pos3{};
	vec3 pos3_{};

	vec3_set(&pos3, move_event->x, move_event->y, 0.0f);

	obs_sceneitem_get_box_transform(item, &transform);

	matrix4_inv(&invTransform, &transform);
	vec3_transform(&transformedPos, &pos3, &invTransform);
	vec3_transform(&pos3_, &transformedPos, &transform);

	if (CloseFloat(pos3.x, pos3_.x) && CloseFloat(pos3.y, pos3_.y) && transformedPos.x >= 0.0f && transformedPos.x <= 1.0f &&
	    transformedPos.y >= 0.0f && transformedPos.y <= 1.0f) {
		auto source = obs_sceneitem_get_source(item);
		obs_mouse_event mouseEvent{};
		mouseEvent.x = transformedPos.x * obs_source_get_base_width(source);
		mouseEvent.y = transformedPos.y * obs_source_get_base_height(source);
		mouseEvent.modifiers = move_event->modifiers;
		obs_source_send_mouse_move(source, &mouseEvent, move_event->mouseLeave);
	}
	return true;
}

bool SourceDock::HandleMouseMoveEvent(QMouseEvent *event)
{
	if (!event)
		return false;
	if (!source)
		return true;
	if (event->buttons() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {

		QSize size = preview->size() * preview->devicePixelRatioF();
		scrollX -= float(event->pos().x() - scrollingFromX) / size.width();
		scrollY -= float(event->pos().y() - scrollingFromY) / size.height();
		if (scrollX < 0.0f)
			scrollX = 0.0;
		if (scrollX > 1.0f)
			scrollX = 1.0f;
		if (scrollY < 0.0f)
			scrollY = 0.0;
		if (scrollY > 1.0f)
			scrollY = 1.0f;
		scrollingFromX = event->pos().x();
		scrollingFromY = event->pos().y();
		return true;
	}

	struct obs_mouse_event mouseEvent = {};

	bool mouseLeave = event->type() == QEvent::Leave;

	if (!mouseLeave) {
		mouseEvent.modifiers = TranslateQtMouseEventModifiers(event);
		mouseLeave = !GetSourceRelativeXY(event->pos().x(), event->pos().y(), mouseEvent.x, mouseEvent.y);
	}

	obs_source_send_mouse_move(source, &mouseEvent, mouseLeave);
	if (!switch_scene_enabled) {
		if (obs_scene_t *scene = obs_scene_from_source(source)) {
			move_event ce{mouseEvent.x, mouseEvent.y, mouseEvent.modifiers, mouseLeave};
			obs_scene_enum_items(scene, HandleSceneMouseMoveEvent, &ce);
		}
	}

	return true;
}

struct wheel_event {
	int32_t x;
	int32_t y;
	uint32_t modifiers;
	int xDelta;
	int yDelta;
};

static bool HandleSceneMouseWheelEvent(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	auto wheel_event = static_cast<struct wheel_event *>(data);

	matrix4 transform{};
	matrix4 invTransform{};
	vec3 transformedPos{};
	vec3 pos3{};
	vec3 pos3_{};

	vec3_set(&pos3, wheel_event->x, wheel_event->y, 0.0f);

	obs_sceneitem_get_box_transform(item, &transform);

	matrix4_inv(&invTransform, &transform);
	vec3_transform(&transformedPos, &pos3, &invTransform);
	vec3_transform(&pos3_, &transformedPos, &transform);

	if (CloseFloat(pos3.x, pos3_.x) && CloseFloat(pos3.y, pos3_.y) && transformedPos.x >= 0.0f && transformedPos.x <= 1.0f &&
	    transformedPos.y >= 0.0f && transformedPos.y <= 1.0f) {
		auto source = obs_sceneitem_get_source(item);
		obs_mouse_event mouseEvent{};
		mouseEvent.x = transformedPos.x * obs_source_get_base_width(source);
		mouseEvent.y = transformedPos.y * obs_source_get_base_height(source);
		mouseEvent.modifiers = wheel_event->modifiers;
		obs_source_send_mouse_wheel(source, &mouseEvent, wheel_event->xDelta, wheel_event->yDelta);
	}
	return true;
}

bool SourceDock::HandleMouseWheelEvent(QWheelEvent *event)
{
	if (!source)
		return true;
	struct obs_mouse_event mouseEvent = {};

	mouseEvent.modifiers = TranslateQtKeyboardEventModifiers(event, true);

	int xDelta = 0;
	int yDelta = 0;

	const QPoint angleDelta = event->angleDelta();
	if (!event->pixelDelta().isNull()) {
		if (angleDelta.x())
			xDelta = event->pixelDelta().x();
		else
			yDelta = event->pixelDelta().y();
	} else {
		if (angleDelta.x())
			xDelta = angleDelta.x();
		else
			yDelta = angleDelta.y();
	}

#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
	const QPointF position = event->position();
	const int x = position.x();
	const int y = position.y();
#else
	const int x = event->pos().x();
	const int y = event->pos().y();
#endif

	const bool insideSource = GetSourceRelativeXY(x, y, mouseEvent.x, mouseEvent.y);
	if ((QGuiApplication::keyboardModifiers() & Qt::ControlModifier) && yDelta != 0) {
		const auto factor = 1.0f + (0.0008f * yDelta);

		zoom *= factor;
		if (zoom < 1.0f)
			zoom = 1.0f;
		if (zoom > 100.0f)
			zoom = 100.0f;

	} else if (insideSource) {
		obs_source_send_mouse_wheel(source, &mouseEvent, xDelta, yDelta);
		if (switch_scene_enabled) {

		} else if (obs_scene_t *scene = obs_scene_from_source(source)) {
			wheel_event ce{mouseEvent.x, mouseEvent.y, mouseEvent.modifiers, xDelta, yDelta};
			obs_scene_enum_items(scene, HandleSceneMouseWheelEvent, &ce);
		}
	}

	return true;
}

bool SourceDock::HandleFocusEvent(QFocusEvent *event)
{
	bool focus = event->type() == QEvent::FocusIn;

	if (source)
		obs_source_send_focus(source, focus);

	return true;
}
struct key_event {
	struct obs_key_event keyEvent;
	bool keyUp;
};

bool HandleSceneKeyEvent(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	auto key_event = static_cast<struct key_event *>(data);
	const auto source = obs_sceneitem_get_source(item);
	obs_source_send_key_click(source, &key_event->keyEvent, key_event->keyUp);
	return true;
}

bool SourceDock::HandleKeyEvent(QKeyEvent *event)
{
	if (!source)
		return true;
	struct obs_key_event keyEvent;

	QByteArray text = event->text().toUtf8();
	keyEvent.modifiers = TranslateQtKeyboardEventModifiers(event, false);
	keyEvent.text = text.data();
	keyEvent.native_modifiers = event->nativeModifiers();
	keyEvent.native_scancode = event->nativeScanCode();
	keyEvent.native_vkey = event->nativeVirtualKey();

	bool keyUp = event->type() == QEvent::KeyRelease;

	obs_source_send_key_click(source, &keyEvent, keyUp);
	if (!switch_scene_enabled) {
		if (obs_scene_t *scene = obs_scene_from_source(source)) {
			key_event ce{keyEvent, keyUp};
			obs_scene_enum_items(scene, HandleSceneKeyEvent, &ce);
		}
	}

	return true;
}

void SourceDock::EnablePreview()
{
	if (preview) {
		if (activeLabel && activeLabel->isVisibleTo(this)) {
			activeLabel->setVisible(false);
			if (!activeFrame) {
				activeFrame = new QFrame;
				auto l = new QHBoxLayout();
				l->setContentsMargins(2, 2, 2, 2);
				activeFrame->setLayout(l);
				replaceWidget(indexOf(preview), activeFrame);
				l->addWidget(preview);
			} else {
				int i = indexOf(preview);
				if (i >= 0) {
					replaceWidget(i, activeFrame);
					activeFrame->layout()->addWidget(preview);
				}
				activeFrame->setVisible(true);
			}
			ActiveChanged();
		} else if (activeFrame) {
			int i = indexOf(activeFrame);
			if (i >= 0) {
				replaceWidget(i, preview);
			}
		}
		preview->setVisible(true);
		preview->show();
		obs_display_add_draw_callback(preview->GetDisplay(), DrawPreview, this);
		if (source)
			obs_source_inc_showing(source);
		return;
	}
	preview = new OBSQTDisplay(this);
	preview->setObjectName(QStringLiteral("preview"));
	preview->setMinimumSize(QSize(24, 24));
	QSizePolicy sizePolicy1(QSizePolicy::Expanding, QSizePolicy::Expanding);
	sizePolicy1.setHorizontalStretch(0);
	sizePolicy1.setVerticalStretch(0);
	sizePolicy1.setHeightForWidth(preview->sizePolicy().hasHeightForWidth());
	preview->setSizePolicy(sizePolicy1);

	preview->setMouseTracking(true);
	preview->setFocusPolicy(Qt::StrongFocus);
	preview->installEventFilter(eventFilter.get());

	auto addDrawCallback = [this]() {
		obs_display_add_draw_callback(preview->GetDisplay(), DrawPreview, this);
	};
	preview->show();
	connect(preview, &OBSQTDisplay::DisplayCreated, addDrawCallback);

	if (activeLabel && activeLabel->isVisibleTo(this)) {
		activeLabel->setVisible(false);
		activeFrame = new QFrame;
		auto l = new QHBoxLayout();
		l->setContentsMargins(2, 2, 2, 2);
		l->addWidget(preview);
		activeFrame->setLayout(l);
		addWidget(activeFrame);
		ActiveChanged();
	} else {
		addWidget(preview);
	}
	if (source)
		obs_source_inc_showing(source);
}

void SourceDock::DisablePreview()
{
	if (!preview)
		return;
	obs_display_remove_draw_callback(preview->GetDisplay(), DrawPreview, this);
	preview->setVisible(false);
	if (activeFrame && activeFrame->isVisibleTo(this)) {
		activeFrame->setVisible(false);
		EnableShowActive();
	}

	obs_source_dec_showing(source);
}

bool SourceDock::PreviewEnabled()
{
	return preview != nullptr && preview->isVisibleTo(this);
}

void SourceDock::EnableVolMeter()
{
	if (obs_volmeter != nullptr)
		return;

	obs_volmeter = obs_volmeter_create(OBS_FADER_LOG);
	if (source)
		obs_volmeter_attach_source(obs_volmeter, source);

	volMeter = new VolumeMeter(nullptr, obs_volmeter);
	volMeter->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);

	obs_volmeter_add_callback(obs_volmeter, OBSVolumeLevel, this);

	if (volMeterWidget) {
		volMeterWidget->layout()->addWidget(volMeter);
		volMeterWidget->setVisible(true);
		return;
	}
	const auto volMeterLayout = new QVBoxLayout;
	volMeterWidget = new QWidget;
	volMeterWidget->setLayout(volMeterLayout);
	volMeterWidget->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
	volMeterLayout->addWidget(volMeter);
	addWidget(volMeterWidget);
}

void SourceDock::DisableVolMeter()
{
	if (!obs_volmeter)
		return;

	volMeterWidget->setVisible(false);

	obs_volmeter_remove_callback(obs_volmeter, OBSVolumeLevel, this);

	auto layout = volMeterWidget->layout();
	while (auto i = layout->itemAt(0)) {
		layout->removeItem(i);
	}
	volMeter->deleteLater();
	volMeter = nullptr;

	obs_volmeter_destroy(obs_volmeter);
	obs_volmeter = nullptr;
}

bool SourceDock::VolMeterEnabled()
{
	return obs_volmeter != nullptr;
}

void SourceDock::UpdateVolControls()
{
	if (!volControl)
		return;
	bool lock = false;
	if (obs_data_t *settings = source ? obs_source_get_private_settings(source) : nullptr) {
		lock = obs_data_get_bool(settings, "volume_locked");
		obs_data_release(settings);
	}
	locked->setChecked(lock);
	mute->setEnabled(!lock);
	mute->setChecked(source ? obs_source_muted(source) : false);
	slider->setEnabled(!lock);
	float mul = source ? obs_source_get_volume(source) : 0.0f;
	float db = obs_mul_to_db(mul);
	float def;
	if (db >= 0.0f)
		def = 1.0f;
	else if (db <= -96.0f)
		def = 0.0f;
	else
		def = (-log10f(-db + LOG_OFFSET_DB) - LOG_RANGE_VAL) / (LOG_OFFSET_VAL - LOG_RANGE_VAL);
	slider->setValue(def * 10000.0f);
}

void SourceDock::EnableVolControls()
{
	if (volControl != nullptr) {
		volControl->setVisible(true);
		if (source) {
			const auto sh = obs_source_get_signal_handler(source);
			signal_handler_connect(sh, "mute", OBSMute, this);
			signal_handler_connect(sh, "volume", OBSVolume, this);
		}
		return;
	}

	volControl = new QWidget;
	volControl->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
	auto *audioLayout = new QHBoxLayout(this);

	locked = new LockedCheckBox();
	locked->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	locked->setFixedSize(16, 16);

	locked->setStyleSheet("background: none");

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(locked, &QCheckBox::checkStateChanged, this, &SourceDock::LockVolumeControl, Qt::DirectConnection);
#else
	connect(locked, &QCheckBox::stateChanged, this, &SourceDock::LockVolumeControl, Qt::DirectConnection);
#endif

	slider = new SliderIgnoreScroll(Qt::Horizontal);
	slider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	slider->setMinimum(0);
	slider->setMaximum(10000);
	slider->setToolTip(QT_UTF8(obs_module_text("VolumeOutput")));

	connect(slider, SIGNAL(valueChanged(int)), this, SLOT(SliderChanged(int)));

	mute = new MuteCheckBox();

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(mute, &QCheckBox::checkStateChanged, this, &SourceDock::MuteVolumeControl, Qt::DirectConnection);
#else
	connect(mute, &QCheckBox::stateChanged, this, &SourceDock::MuteVolumeControl, Qt::DirectConnection);
#endif

	if (source) {
		const auto sh = obs_source_get_signal_handler(source);
		signal_handler_connect(sh, "mute", OBSMute, this);
		signal_handler_connect(sh, "volume", OBSVolume, this);
	}

	audioLayout->addWidget(locked);
	audioLayout->addWidget(slider);
	audioLayout->addWidget(mute);

	volControl->setLayout(audioLayout);
	addWidget(volControl);

	UpdateVolControls();
}

void SourceDock::DisableVolControls()
{
	if (!volControl)
		return;
	if (source) {
		const auto sh = obs_source_get_signal_handler(source);
		signal_handler_disconnect(sh, "mute", OBSMute, this);
		signal_handler_disconnect(sh, "volume", OBSVolume, this);
	}
	volControl->setVisible(false);
}
bool SourceDock::VolControlsEnabled()
{
	return volControl != nullptr && volControl->isVisibleTo(this);
}

void SourceDock::EnableMediaControls()
{
	if (mediaControl != nullptr) {
		mediaControl->SetSource(OBSGetWeakRef(source));
		mediaControl->setVisible(true);
		return;
	}
	mediaControl = new MediaControl(OBSGetWeakRef(source), showTimeDecimals, showTimeRemaining);
	mediaControl->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
	addWidget(mediaControl);
}

void SourceDock::DisableMediaControls()
{
	if (!mediaControl)
		return;
	showTimeDecimals = mediaControl->GetShowMs();
	showTimeRemaining = mediaControl->GetShowTimeRemaining();
	mediaControl->SetSource(nullptr);
	mediaControl->setVisible(false);
}

bool SourceDock::MediaControlsEnabled()
{
	return mediaControl != nullptr && mediaControl->isVisibleTo(this);
}

void SourceDock::EnableSwitchScene()
{
	if (!obs_source_is_scene(source))
		return;
	switch_scene_enabled = true;
}

void SourceDock::DisableSwitchScene()
{
	switch_scene_enabled = false;
}

bool SourceDock::SwitchSceneEnabled()
{
	return switch_scene_enabled;
}

void SourceDock::EnableShowActive()
{
	if (preview && preview->isVisibleTo(this)) {
		if (activeFrame) {
			replaceWidget(indexOf(preview), activeFrame);
			activeFrame->setVisible(true);
			activeFrame->layout()->addWidget(preview);
			ActiveChanged();
			return;
		}
		activeFrame = new QFrame;
		auto l = new QHBoxLayout();
		l->setContentsMargins(2, 2, 2, 2);
		activeFrame->setLayout(l);
		replaceWidget(indexOf(preview), activeFrame);
		l->addWidget(preview);
		ActiveChanged();
		signal_handler_t *sh = obs_source_get_signal_handler(source);
		if (sh) {
			signal_handler_disconnect(sh, "activate", OBSActiveChanged, this);
			signal_handler_disconnect(sh, "deactivate", OBSActiveChanged, this);
			signal_handler_connect(sh, "activate", OBSActiveChanged, this);
			signal_handler_connect(sh, "deactivate", OBSActiveChanged, this);
		}
		return;
	}
	if (activeLabel) {
		activeLabel->setVisible(true);
		signal_handler_t *sh = obs_source_get_signal_handler(source);
		if (sh) {
			signal_handler_disconnect(sh, "activate", OBSActiveChanged, this);
			signal_handler_disconnect(sh, "deactivate", OBSActiveChanged, this);
			signal_handler_connect(sh, "activate", OBSActiveChanged, this);
			signal_handler_connect(sh, "deactivate", OBSActiveChanged, this);
		}
		return;
	}

	activeLabel = new QLabel;
	activeLabel->setAlignment(Qt::AlignCenter);
	activeLabel->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
	ActiveChanged();
	addWidget(activeLabel);
	signal_handler_t *sh = obs_source_get_signal_handler(source);
	if (sh) {
		signal_handler_disconnect(sh, "activate", OBSActiveChanged, this);
		signal_handler_disconnect(sh, "deactivate", OBSActiveChanged, this);
		signal_handler_connect(sh, "activate", OBSActiveChanged, this);
		signal_handler_connect(sh, "deactivate", OBSActiveChanged, this);
	}
}

void SourceDock::DisableShowActive()
{
	signal_handler_t *sh = obs_source_get_signal_handler(source);
	if (sh) {
		signal_handler_disconnect(sh, "activate", OBSActiveChanged, this);
		signal_handler_disconnect(sh, "deactivate", OBSActiveChanged, this);
	}
	if (activeLabel) {
		activeLabel->setVisible(false);
	}
	if (activeFrame) {
		if (preview && preview->isVisibleTo(this) && activeFrame->isVisibleTo(this)) {
			replaceWidget(indexOf(activeFrame), preview);
		}
		activeFrame->setVisible(false);
	}
}
bool SourceDock::ShowActiveEnabled()
{
	return (activeLabel != nullptr && activeLabel->isVisibleTo(this)) ||
	       (activeFrame != nullptr && activeFrame->isVisibleTo(this));
}

void SourceDock::EnableSceneItems()
{
	obs_scene_t *scene = obs_scene_from_source(source);
	if (!scene)
		scene = obs_group_from_source(source);
	if (!scene)
		return;
	if (!sceneItems) {
		sceneItemsScrollArea = new QScrollArea;
		sceneItemsScrollArea->setObjectName(QString::fromUtf8("vScrollArea"));
		sceneItemsScrollArea->setFrameShape(QFrame::StyledPanel);
		sceneItemsScrollArea->setFrameShadow(QFrame::Sunken);
		sceneItemsScrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
		sceneItemsScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		sceneItemsScrollArea->setWidgetResizable(true);
		sceneItemsScrollArea->setContentsMargins(0, 0, 0, 0);

		auto layout = new QGridLayout;
		sceneItems = new QWidget;
		sceneItems->setContentsMargins(0, 0, 0, 0);
		sceneItems->setObjectName(QStringLiteral("contextContainer"));
		sceneItems->setLayout(layout);
		layout->setColumnStretch(0, 1);
		sceneItems->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Maximum);

		sceneItemsScrollArea->setWidget(sceneItems);
		addWidget(sceneItemsScrollArea);

	} else {
		sceneItems->setVisible(true);
		sceneItemsScrollArea->setVisible(true);
	}
	int count = 0;
	obs_scene_enum_items(scene, GetSceneItemCount, &count);
	sceneItems->layout()->setProperty("sceneItemCount", count);
	sceneItems->layout()->setProperty("row", 0);
	sceneItems->layout()->setProperty("indent", 0);
	obs_scene_enum_items(scene, AddSceneItem, sceneItems->layout());

	auto itemVisible = [](void *data, calldata_t *cd) {
		const auto dock = static_cast<SourceDock *>(data);
		const auto curItem = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));

		const int id = (int)obs_sceneitem_get_id(curItem);
		QMetaObject::invokeMethod(dock, "VisibilityChanged", Qt::QueuedConnection, Q_ARG(int, id));
	};

	auto refreshItems = [](void *data, calldata_t *cd) {
		UNUSED_PARAMETER(cd);
		const auto dock = static_cast<SourceDock *>(data);
		QMetaObject::invokeMethod(dock, "RefreshItems", Qt::QueuedConnection);
	};

	signal_handler_t *signal = obs_source_get_signal_handler(source);

	addSignal.Connect(signal, "item_add", refreshItems, this);
	removeSignal.Connect(signal, "item_remove", refreshItems, this);
	reorderSignal.Connect(signal, "reorder", refreshItems, this);
	refreshSignal.Connect(signal, "refresh", refreshItems, this);
	visibleSignal.Connect(signal, "item_visible", itemVisible, this);
}

void SourceDock::VisibilityChanged(int id)
{
	auto layout = dynamic_cast<QGridLayout *>(sceneItems->layout());
	auto count = layout->rowCount();

	for (int i = 0; i < count; i++) {
		QLayoutItem *item = layout->itemAtPosition(i, 3);
		if (!item)
			continue;
		QWidget *w = item->widget();
		if (!w)
			continue;
		if (id != w->property("id").toInt())
			continue;
		auto scene = obs_scene_from_source(source);
		if (!scene)
			scene = obs_group_from_source(source);
		obs_sceneitem_t *sceneitem = obs_scene_find_sceneitem_by_id(scene, id);

		auto checkBox = dynamic_cast<QCheckBox *>(w);
		checkBox->setChecked(obs_sceneitem_visible(sceneitem));
	}
}

void SourceDock::RefreshItems()
{
	DisableSceneItems();
	EnableSceneItems();
}

bool SourceDock::GetSceneItemCount(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	int *count = (int *)data;
	if (obs_sceneitem_is_group(item))
		obs_scene_enum_items(obs_group_from_source(obs_sceneitem_get_source(item)), GetSceneItemCount, count);
	(*count)++;
	return true;
}

bool SourceDock::AddSceneItem(obs_scene_t *scene, obs_sceneitem_t *item, void *data)
{
	UNUSED_PARAMETER(scene);
	QGridLayout *layout = static_cast<QGridLayout *>(data);
	int indent = layout->property("indent").toInt();
	if (obs_sceneitem_is_group(item)) {
		indent++;
		layout->setProperty("indent", indent);
		obs_scene_enum_items(obs_group_from_source(obs_sceneitem_get_source(item)), AddSceneItem, data);
		indent--;
		layout->setProperty("indent", indent);
	}

	auto source = obs_sceneitem_get_source(item);
	int sceneItemCount = layout->property("sceneItemCount").toInt();
	int row = layout->property("row").toInt();
	row++;
	layout->setProperty("row", row);
	row = sceneItemCount - row;
	auto name = QString(indent * 4, ' ') + QT_UTF8(obs_source_get_name(source));
	auto label = new QLabel(name);
	layout->addWidget(label, row, 0, Qt::AlignLeft | Qt::AlignVCenter);

	if (obs_is_source_configurable(obs_source_get_id(source))) {
		auto prop = new QPushButton();
		prop->setObjectName(QStringLiteral("sourcePropertiesButton"));
		prop->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		prop->setFixedSize(16, 16);
		prop->setFlat(true);
		layout->addWidget(prop, row, 1, Qt::AlignCenter);

		auto openProps = [source]() {
			obs_frontend_open_source_properties(source);
		};
		connect(prop, &QAbstractButton::clicked, openProps);
	}

	auto filters = new QPushButton();
	filters->setObjectName(QStringLiteral("sourceFiltersButton"));
	filters->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	filters->setFixedSize(16, 16);
	filters->setFlat(true);
	layout->addWidget(filters, row, 2, Qt::AlignCenter);

	auto openFilters = [source]() {
		obs_frontend_open_source_filters(source);
	};

	connect(filters, &QAbstractButton::clicked, openFilters);

	auto vis = new VisibilityCheckBox();
	vis->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	vis->setFixedSize(16, 16);
	vis->setChecked(obs_sceneitem_visible(item));
	vis->setStyleSheet("background: none");
	vis->setProperty("id", (int)obs_sceneitem_get_id(item));
	layout->addWidget(vis, row, 3, Qt::AlignCenter);

	auto setItemVisible = [item](bool val) {
		obs_sceneitem_set_visible(item, val);
	};

	connect(vis, &QAbstractButton::clicked, setItemVisible);
	return true;
}

void SourceDock::DisableSceneItems()
{
	if (!sceneItems)
		return;

	sceneItemsScrollArea->setVisible(false);
	sceneItems->setVisible(false);
	const auto layout = sceneItems->layout();
	for (auto i = layout->count() - 1; i >= 0; i--) {
		auto item = layout->takeAt(i);
		layout->removeWidget(item->widget());
		delete item->widget();
	}
	visibleSignal.Disconnect();
	addSignal.Disconnect();
	removeSignal.Disconnect();
	reorderSignal.Disconnect();
	refreshSignal.Disconnect();
}
bool SourceDock::SceneItemsEnabled()
{
	return sceneItems != nullptr && sceneItems->isVisibleTo(this);
}

void SourceDock::EnableProperties()
{
	if (propertiesButton) {
		propertiesButton->setVisible(true);
		return;
	}

	propertiesButton = new QPushButton;
	propertiesButton->setObjectName(QStringLiteral("sourcePropertiesButton"));
	propertiesButton->setText(QT_UTF8(obs_module_text("Properties")));
	addWidget(propertiesButton);
	auto openProps = [this]() {
		obs_frontend_open_source_properties(source);
	};
	connect(propertiesButton, &QAbstractButton::clicked, openProps);
}

void SourceDock::DisableProperties()
{
	if (!propertiesButton)
		return;
	propertiesButton->setVisible(false);
}

bool SourceDock::PropertiesEnabled()
{
	return propertiesButton != nullptr && propertiesButton->isVisible();
}

void SourceDock::EnableFilters()
{
	if (filtersButton) {
		filtersButton->setVisible(true);
		return;
	}
	filtersButton = new QPushButton;
	filtersButton->setObjectName(QStringLiteral("sourceFiltersButton"));
	filtersButton->setText(QT_UTF8(obs_module_text("Filters")));
	addWidget(filtersButton);
	auto openProps = [this]() {
		obs_frontend_open_source_filters(source);
	};
	connect(filtersButton, &QAbstractButton::clicked, openProps);
}

void SourceDock::DisableFilters()
{
	if (!filtersButton)
		return;
	filtersButton->setVisible(false);
}

bool SourceDock::FiltersEnabled()
{
	return filtersButton != nullptr && filtersButton->isVisibleTo(this);
}

static inline QColor color_from_int(long long val)
{
	return QColor(val & 0xff, (val >> 8) & 0xff, (val >> 16) & 0xff, (val >> 24) & 0xff);
}

static inline long long color_to_int(QColor color)
{
	auto shift = [&](unsigned val, int shift) {
		return ((val & 0xff) << shift);
	};

	return shift(color.red(), 0) | shift(color.green(), 8) | shift(color.blue(), 16) | shift(color.alpha(), 24);
}

void SourceDock::EnableTextInput()
{
	if (textInput) {
		textInput->setVisible(true);
		textInputTimer->start(1000);
		return;
	}

	textInput = new QPlainTextEdit;
	textInput->setObjectName(QStringLiteral("textInput"));
	ApplyCustomTextInputStyle();
	textInput->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(textInput, &QPlainTextEdit::customContextMenuRequested, [this]() {
		auto menu = textInput->createStandardContextMenu();
		menu->addSeparator();
		auto m = menu->addMenu(obs_module_text("CustomStyle"));
		m->addAction(QString::fromUtf8(obs_module_text("Font")), [this]() {
			QFontDialog::FontDialogOptions options;
			bool success = false;
#ifndef _WIN32
			options = QFontDialog::DontUseNativeDialog;
#endif
			QFont font;
			if (textInputCustomStyle) {
				auto fam = obs_data_get_string(textInputCustomStyle, "font-family");
				if (fam && strlen(fam))
					font.setFamily(fam);
				auto st = obs_data_get_int(textInputCustomStyle, "font-style");
				if (st)
					font.setStyle((QFont::Style)st);
				auto w = obs_data_get_int(textInputCustomStyle, "font-weight");
				if (w)
					font.setWeight((QFont::Weight)w);

				auto s = obs_data_get_int(textInputCustomStyle, "font-size");
				if (s)
					font.setPointSize(s);
			}
			font = QFontDialog::getFont(
				&success, font, this,
				QString::fromUtf8(obs_frontend_get_locale_string("Basic.PropertiesWindow.SelectFont.WindowTitle")),
				options);
			if (!success)
				return;
			if (!textInputCustomStyle)
				textInputCustomStyle = obs_data_create();
			obs_data_set_string(textInputCustomStyle, "font-family", font.family().toUtf8().constData());
			obs_data_set_int(textInputCustomStyle, "font-style", font.style());
			obs_data_set_int(textInputCustomStyle, "font-weight", font.weight());
			obs_data_set_int(textInputCustomStyle, "font-size", font.pointSize());
			ApplyCustomTextInputStyle();
		});
		m->addAction(QString::fromUtf8(obs_module_text("BackgroundColor")), [this]() {
			QColor color;
			if (textInputCustomStyle) {
				auto color_int = obs_data_get_int(textInputCustomStyle, "background-color");
				if (color_int)
					color = color_from_int(color_int);
			}
			QColorDialog::ColorDialogOptions options;
#ifdef __linux__
			// TODO: Revisit hang on Ubuntu with native dialog
			options |= QColorDialog::DontUseNativeDialog;
#endif
			color = QColorDialog::getColor(color, this, QString::fromUtf8(obs_module_text("BackgroundColor")), options);

			if (!color.isValid())
				return;
			color.setAlpha(255);
			if (!textInputCustomStyle)
				textInputCustomStyle = obs_data_create();
			obs_data_set_int(textInputCustomStyle, "background-color", color_to_int(color));
			ApplyCustomTextInputStyle();
		});
		m->addAction(QString::fromUtf8(obs_module_text("TextColor")), [this]() {
			QColor color;
			if (textInputCustomStyle) {
				auto color_int = obs_data_get_int(textInputCustomStyle, "text-color");
				if (color_int)
					color = color_from_int(color_int);
			}
			QColorDialog::ColorDialogOptions options;
#ifdef __linux__
			// TODO: Revisit hang on Ubuntu with native dialog
			options |= QColorDialog::DontUseNativeDialog;
#endif
			color = QColorDialog::getColor(color, this, QString::fromUtf8(obs_module_text("TextColor")), options);

			if (!color.isValid())
				return;
			color.setAlpha(255);
			if (!textInputCustomStyle)
				textInputCustomStyle = obs_data_create();
			obs_data_set_int(textInputCustomStyle, "text-color", color_to_int(color));
			ApplyCustomTextInputStyle();
		});
		m->addSeparator();
		m->addAction(QString::fromUtf8(obs_module_text("Clear")), [this]() {
			if (!textInputCustomStyle)
				return;
			obs_data_release(textInputCustomStyle);
			textInputCustomStyle = nullptr;
			ApplyCustomTextInputStyle();
		});
		menu->exec(QCursor::pos());
		delete menu;
	});

	if (auto *settings = source ? obs_source_get_settings(source) : nullptr) {
		textInput->setPlainText(QT_UTF8(obs_data_get_string(settings, "text")));
		obs_data_release(settings);
	}

	addWidget(textInput);
	auto changeText = [this]() {
		if (auto *settings = source ? obs_source_get_settings(source) : nullptr) {
			if (textInput->toPlainText() != QT_UTF8(obs_data_get_string(settings, "text"))) {
				obs_data_set_string(settings, "text", QT_TO_UTF8(textInput->toPlainText()));
				obs_source_update(source, nullptr);
			}
			obs_data_release(settings);
		}
	};
	connect(textInput, &QPlainTextEdit::textChanged, changeText);

	textInputTimer = new QTimer(this);
	connect(textInputTimer, &QTimer::timeout, this, [=]() {
		if (auto *settings = source ? obs_source_get_settings(source) : nullptr) {
			const auto text = QT_UTF8(obs_data_get_string(settings, "text"));
			if (textInput->toPlainText() != text) {
				textInput->setPlainText(text);
			}
			obs_data_release(settings);
		}
	});
	textInputTimer->start(1000);
}

void SourceDock::DisableTextInput()
{
	if (!textInput)
		return;
	textInputTimer->stop();

	textInput->setVisible(false);
	textInput = nullptr;
}

bool SourceDock::TextInputEnabled()
{
	return textInput != nullptr && textInput->isVisibleTo(this);
}

obs_data_t *SourceDock::GetCustomTextInputStyle()
{
	return textInputCustomStyle;
}

void SourceDock::SetCustomTextInputStyle(obs_data_t *ns)
{
	obs_data_release(textInputCustomStyle);
	obs_data_addref(ns);
	textInputCustomStyle = ns;
	ApplyCustomTextInputStyle();
}

void SourceDock::ApplyCustomTextInputStyle()
{
	if (!textInput)
		return;
	if (!textInputCustomStyle) {
		textInput->setStyleSheet("");
		return;
	}
	QString style = QString::fromUtf8("QPlainTextEdit { \n");
	auto fam = obs_data_get_string(textInputCustomStyle, "font-family");
	if (fam && strlen(fam))
		style += QString("font-family: \"%1\";\n").arg(QString::fromUtf8(fam));
	auto st = obs_data_get_int(textInputCustomStyle, "font-style");
	if (st == QFont::StyleItalic) {
		style += "font-style: italic;\n";
	}
	auto w = obs_data_get_int(textInputCustomStyle, "font-weight");
	if (w) {
		style += QString("font-weight: %1;\n").arg(w);
	}
	auto s = obs_data_get_int(textInputCustomStyle, "font-size");
	if (s)
		style += QString("font-size: %1px;\n").arg(s);
	auto color_int = obs_data_get_int(textInputCustomStyle, "background-color");
	if (color_int) {
		auto color = color_from_int(color_int);
		style += QString("background-color: %1;\n").arg(color.name(QColor::HexRgb));
	}
	color_int = obs_data_get_int(textInputCustomStyle, "text-color");
	if (color_int) {
		auto color = color_from_int(color_int);
		style += QString("color: %1;\n").arg(color.name(QColor::HexRgb));
	}
	style += QString::fromUtf8("}");
	textInput->setStyleSheet(style);
}

void SourceDock::SetSource(const OBSSource source_)
{
	if (source_ == source)
		return;
	if (preview && preview->isVisibleTo(this) && source)
		obs_source_dec_showing(source);

	if (obs_volmeter)
		obs_volmeter_detach_source(obs_volmeter);

	if (volControl && volControl->isVisibleTo(this) && source) {
		auto sh = obs_source_get_signal_handler(source);
		signal_handler_disconnect(sh, "mute", OBSMute, this);
		signal_handler_disconnect(sh, "volume", OBSVolume, this);
	}

	source = source_;

	// Update collapse header label
	UpdateCollapseState();

	UpdateVolControls();
	ActiveChanged();

	if (textInput && textInput->isVisibleTo(this)) {
		if (auto *settings = source ? obs_source_get_settings(source) : nullptr) {
			const auto text = QT_UTF8(obs_data_get_string(settings, "text"));
			if (textInput->toPlainText() != text) {
				textInput->setPlainText(text);
			}
			obs_data_release(settings);
			if (strncmp(obs_source_get_id(source), "text_", 5) == 0)
				textInput->setFocus();
		} else if (!textInput->toPlainText().isEmpty()) {
			textInput->setPlainText("");
		}
	}
	if (mediaControl && mediaControl->isVisibleTo(this)) {
		mediaControl->SetSource(OBSGetWeakRef(source));
	}

	if (!source)
		return;

	if (volControl && volControl->isVisibleTo(this)) {
		auto sh = obs_source_get_signal_handler(source);
		signal_handler_connect(sh, "mute", OBSMute, this);
		signal_handler_connect(sh, "volume", OBSVolume, this);
	}

	if (obs_volmeter)
		obs_volmeter_attach_source(obs_volmeter, source);

	if (preview && preview->isVisibleTo(this))
		obs_source_inc_showing(source);
}

OBSSource SourceDock::GetSource()
{
	return source;
}

void SourceDock::setAction(QAction *a)
{
	action = a;
}

void SourceDock::SetZoom(float zoom)
{
	if (zoom < 1.0f)
		return;
	this->zoom = zoom;
}

void SourceDock::SetScrollX(float scroll)
{
	if (scroll < 0.0f || scroll > 1.0f)
		return;
	scrollX = scroll;
}

void SourceDock::SetScrollY(float scroll)
{
	if (scroll < 0.0f || scroll > 1.0f)
		return;
	scrollY = scroll;
}

QByteArray SourceDock::saveSplitState()
{
	return saveState();
}

bool SourceDock::restoreSplitState(const QByteArray &splitState)
{
	return restoreState(splitState);
}

LockedCheckBox::LockedCheckBox()
{
	setProperty("lockCheckBox", true);
	setProperty("class", "indicator-lock");
}

LockedCheckBox::LockedCheckBox(QWidget *parent) : QCheckBox(parent)
{
	setProperty("lockCheckBox", true);
	setProperty("class", "indicator-lock");
}

VisibilityCheckBox::VisibilityCheckBox()
{
	setProperty("visibilityCheckBox", true);
	setProperty("class", "indicator-visibility");
}

VisibilityCheckBox::VisibilityCheckBox(QWidget *parent) : QCheckBox(parent)
{
	setProperty("visibilityCheckBox", true);
	setProperty("class", "indicator-visibility");
}

MuteCheckBox::MuteCheckBox()
{
	setProperty("muteCheckBox", true);
	setProperty("class", "indicator-mute");
}

MuteCheckBox::MuteCheckBox(QWidget *parent) : QCheckBox(parent)
{
	setProperty("muteCheckBox", true);
	setProperty("class", "indicator-mute");
}

SliderIgnoreScroll::SliderIgnoreScroll(QWidget *parent) : QSlider(parent)
{
	setFocusPolicy(Qt::StrongFocus);
}

SliderIgnoreScroll::SliderIgnoreScroll(Qt::Orientation orientation, QWidget *parent) : QSlider(parent)
{
	setFocusPolicy(Qt::StrongFocus);
	setOrientation(orientation);
}

void SliderIgnoreScroll::wheelEvent(QWheelEvent *event)
{
	if (!hasFocus())
		event->ignore();
	else
		QSlider::wheelEvent(event);
}
