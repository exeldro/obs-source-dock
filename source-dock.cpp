#include "source-dock.hpp"
#include <obs-module.h>
#include <QGuiApplication>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QSizePolicy>
#include <QToolButton>
#include <QWidgetAction>
#include <QWindow>
#include <QScreen>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QSplitter>
#include <QFont>
#include <QFontDialog>
#include <QColorDialog>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QTimer>

#include "properties-view.hpp"

#include "alignment-selector.hpp"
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
			obs_data_set_bool(dock, "transform", it->TransformEnabled());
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
					if (obs_data_get_bool(dock, "transform"))
						tmp->EnableTransform();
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
			if (sn && scene_name && strcmp(sn, scene_name) == 0) {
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
					if (sn && strcmp(sn, child_name) == 0) {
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
			if (sn && scene_name && strcmp(sn, scene_name) == 0) {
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
					if (sn && strcmp(sn, child_name) == 0) {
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

namespace {

const uint32_t xformAlignMap[] = {
	OBS_ALIGN_TOP | OBS_ALIGN_LEFT,
	OBS_ALIGN_TOP,
	OBS_ALIGN_TOP | OBS_ALIGN_RIGHT,
	OBS_ALIGN_LEFT,
	OBS_ALIGN_CENTER,
	OBS_ALIGN_RIGHT,
	OBS_ALIGN_BOTTOM | OBS_ALIGN_LEFT,
	OBS_ALIGN_BOTTOM,
	OBS_ALIGN_BOTTOM | OBS_ALIGN_RIGHT};

int xformAlignToIndex(uint32_t align)
{
	for (int i = 0; i < 9; ++i)
		if (xformAlignMap[i] == align)
			return i;
	return 4;
}

void XformGetBox(obs_sceneitem_t *item, vec3 &tl, vec3 &br)
{
	matrix4 boxTransform;
	obs_sceneitem_get_box_transform(item, &boxTransform);

	vec3_set(&tl, M_INFINITE, M_INFINITE, 0.0f);
	vec3_set(&br, -M_INFINITE, -M_INFINITE, 0.0f);

	auto getMinPos = [&](float x, float y) {
		vec3 pos;
		vec3_set(&pos, x, y, 0.0f);
		vec3_transform(&pos, &pos, &boxTransform);
		vec3_min(&tl, &tl, &pos);
		vec3_max(&br, &br, &pos);
	};

	getMinPos(0.0f, 0.0f);
	getMinPos(1.0f, 0.0f);
	getMinPos(0.0f, 1.0f);
	getMinPos(1.0f, 1.0f);
}

vec3 XformGetTL(obs_sceneitem_t *item)
{
	vec3 tl, br;
	XformGetBox(item, tl, br);
	return tl;
}

void XformSetTL(obs_sceneitem_t *item, const vec3 &tl)
{
	vec3 newTL;
	vec2 pos;

	obs_sceneitem_get_pos(item, &pos);
	newTL = XformGetTL(item);
	pos.x += tl.x - newTL.x;
	pos.y += tl.y - newTL.y;
	obs_sceneitem_set_pos(item, &pos);
}

} // namespace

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
	DisableTransform();
	DisableSceneItems();
	DisableShowActive();
	DisableVolMeter();
	DisableVolControls();
	DisableMediaControls();
	DisablePreview();
	obs_data_release(textInputCustomStyle);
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
		if (sn && scene_name && strcmp(sn, scene_name) == 0) {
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
				if (sn && strcmp(sn, child_name) == 0) {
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
		if (sn && scene_name && strcmp(sn, scene_name) == 0) {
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
				if (sn && strcmp(sn, child_name) == 0) {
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

	auto transform = new QPushButton();
	transform->setObjectName(QStringLiteral("sourceTransformButton"));
	transform->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	transform->setFixedSize(16, 16);
	transform->setFlat(true);
	layout->addWidget(transform, row, 3, Qt::AlignCenter);

	auto openTransform = [item]() {
		obs_frontend_open_sceneitem_edit_transform(item);
	};
	connect(transform, &QAbstractButton::clicked, openTransform);

	auto vis = new VisibilityCheckBox();
	vis->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	vis->setFixedSize(16, 16);
	vis->setChecked(obs_sceneitem_visible(item));
	vis->setStyleSheet("background: none");
	vis->setProperty("id", (int)obs_sceneitem_get_id(item));
	layout->addWidget(vis, row, 4, Qt::AlignCenter);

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

/* -------------------------------------------------------- */

class PropertiesViewAutoHeight : public QObject {
public:
	PropertiesViewAutoHeight(OBSPropertiesView *v) : QObject(v), view(v)
	{
		view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		if (auto *w = static_cast<QScrollArea *>(view)->widget())
			w->installEventFilter(this);
		Sync();
	}

	void Sync()
	{
		auto *w = static_cast<QScrollArea *>(view)->widget();
		if (!w)
			return;
		int h = w->sizeHint().height();
		if (h <= 0)
			h = w->minimumSizeHint().height();
		if (h < 40)
			h = 40;
		view->setMinimumHeight(h);
		view->setMaximumHeight(h);
	}

protected:
	bool eventFilter(QObject *, QEvent *e) override
	{
		if (e->type() == QEvent::LayoutRequest ||
		    e->type() == QEvent::Resize) {
			QMetaObject::invokeMethod(
				this, [this]() { Sync(); },
				Qt::QueuedConnection);
		}
		return false;
	}

private:
	OBSPropertiesView *view;
};

class FilterCollapsibleSection : public QWidget {
public:
	FilterCollapsibleSection(const QString &title, QWidget *body,
				 QWidget *parent = nullptr)
		: QWidget(parent), body_(body)
	{
		auto *v = new QVBoxLayout(this);
		v->setContentsMargins(0, 0, 0, 0);
		v->setSpacing(0);

		headerBar_ = new QWidget(this);
		headerBar_->setObjectName(QStringLiteral("filterHeaderBar"));
		headerBar_->setStyleSheet(
			"QWidget#filterHeaderBar { border: 1px solid #444;"
			"  background-color: #333; }");
		auto *headerBar = headerBar_;
		auto *hl = new QHBoxLayout(headerBar);
		hl->setContentsMargins(6, 1, 6, 1);
		hl->setSpacing(6);

		enabled_ = new VisibilityCheckBox();
		enabled_->setFixedSize(16, 16);
		enabled_->setChecked(true);
		enabled_->setStyleSheet("background: none; border: none;");
		hl->addWidget(enabled_);

		header_ = new QToolButton(headerBar);
		header_->setText(title);
		header_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		header_->setArrowType(Qt::DownArrow);
		header_->setCheckable(true);
		header_->setChecked(true);
		header_->setSizePolicy(QSizePolicy::Expanding,
				       QSizePolicy::Fixed);
		header_->setStyleSheet(
			"QToolButton { text-align: left; padding: 6px;"
			"  border: none; background-color: transparent;"
			"  color: #ddd; font-weight: bold; }"
			"QToolButton:hover { background-color: #3a3a3a; }");
		hl->addWidget(header_, 1);

		remove_ = new QToolButton(headerBar);
		remove_->setText(QString::fromUtf8("\xC3\x97"));
		remove_->setFixedSize(20, 20);
		remove_->setAutoRaise(true);
		remove_->setToolTip(QStringLiteral("Remove filter"));
		remove_->setStyleSheet(
			"QToolButton { color: #ddd; font-weight: bold;"
			"  border: none; background-color: transparent; }"
			"QToolButton:hover { background-color: #663333;"
			"  color: #fff; border-radius: 3px; }");
		hl->addWidget(remove_);

		body_->setParent(this);
		v->addWidget(headerBar);
		v->addWidget(body_);

		QObject::connect(header_, &QToolButton::toggled, this,
			[this](bool checked) { setExpanded(checked); });
	}

	void setExpanded(bool expanded)
	{
		QSignalBlocker b(header_);
		header_->setChecked(expanded);
		body_->setVisible(expanded);
		header_->setArrowType(expanded ? Qt::DownArrow
					       : Qt::RightArrow);
	}

	bool isExpanded() const { return header_->isChecked(); }

	void setTitle(const QString &title) { header_->setText(title); }

	VisibilityCheckBox *enabledCheckBox() { return enabled_; }
	QToolButton *removeButton() { return remove_; }
	QToolButton *headerButton() { return header_; }

	void setSelected(bool sel)
	{
		if (selected_ == sel)
			return;
		selected_ = sel;
		headerBar_->setStyleSheet(
			sel ? "QWidget#filterHeaderBar { border: 1px solid #5b8dee;"
			      "  background-color: #333; }"
			    : "QWidget#filterHeaderBar { border: 1px solid #444;"
			      "  background-color: #333; }");
	}

private:
	QWidget *headerBar_ = nullptr;
	QToolButton *header_ = nullptr;
	QWidget *body_ = nullptr;
	VisibilityCheckBox *enabled_ = nullptr;
	QToolButton *remove_ = nullptr;
	bool selected_ = false;
};

static void source_dock_collect_filter(obs_source_t *, obs_source_t *child,
				       void *param)
{
	auto *vec = static_cast<std::vector<obs_source_t *> *>(param);
	vec->push_back(child);
}

/* -------------------------------------------------------- */

void SourceDock::EnableProperties()
{
	propertiesEnabled_ = true;
	if (propertiesView) {
		propertiesView->setVisible(true);
		return;
	}
	if (!source)
		return;

	OBSDataAutoRelease settings = obs_source_get_settings(source);
	propertiesView = new OBSPropertiesView(
		settings.Get(), source.Get(),
		(PropertiesReloadCallback)obs_source_properties, nullptr,
		(PropertiesVisualUpdateCb)obs_source_update);
	propertiesView->setMinimumHeight(100);
	addWidget(propertiesView);
}

void SourceDock::DisableProperties()
{
	propertiesEnabled_ = false;
	if (!propertiesView)
		return;
	propertiesView->setVisible(false);
}

bool SourceDock::PropertiesEnabled()
{
	return propertiesEnabled_;
}

void SourceDock::CreateFiltersWidget()
{
	if (filtersPanel)
		return;

	filtersScroll = new QScrollArea();
	filtersScroll->setWidgetResizable(true);
	filtersScroll->setFrameShape(QFrame::NoFrame);
	filtersContainer = new QWidget();
	filtersLayout = new QVBoxLayout(filtersContainer);
	filtersLayout->setContentsMargins(0, 0, 0, 0);
	filtersLayout->setSpacing(0);
	filtersLayout->addStretch();
	filtersScroll->setWidget(filtersContainer);

	auto *toolbar = new QWidget();
	auto *tbLayout = new QHBoxLayout(toolbar);
	tbLayout->setContentsMargins(4, 2, 4, 2);
	tbLayout->setSpacing(2);

	auto makeToolBtn = [](const QString &text, const QString &tip) {
		auto *b = new QPushButton(text);
		b->setFixedSize(22, 22);
		b->setFlat(true);
		b->setToolTip(tip);
		b->setStyleSheet(
			"QPushButton { padding: 0; font-weight: bold;"
			"  border: 1px solid #444; background-color: #2a2a2a;"
			"  color: #ddd; border-radius: 3px; }"
			"QPushButton:hover:enabled { background-color: #3a3a3a; }"
			"QPushButton:disabled { color: #666; border-color: #333; }");
		return b;
	};

	addFilterButton = makeToolBtn(QStringLiteral("+"),
				      QStringLiteral("Add filter"));
	connect(addFilterButton, &QPushButton::clicked, this,
		&SourceDock::ShowAddFilterMenu);
	tbLayout->addWidget(addFilterButton);

	removeFilterButton = makeToolBtn(QString::fromUtf8("\xE2\x88\x92"),
					 QStringLiteral("Remove filter"));
	removeFilterButton->setEnabled(false);
	connect(removeFilterButton, &QPushButton::clicked, this, [this]() {
		if (source && selectedFilter)
			obs_source_filter_remove(source, selectedFilter);
	});
	tbLayout->addWidget(removeFilterButton);

	moveFilterUpButton = makeToolBtn(QString::fromUtf8("\xE2\x86\x91"),
					 QStringLiteral("Move filter up"));
	moveFilterUpButton->setEnabled(false);
	connect(moveFilterUpButton, &QPushButton::clicked, this,
		[this]() { MoveSelectedFilter(true); });
	tbLayout->addWidget(moveFilterUpButton);

	moveFilterDownButton = makeToolBtn(QString::fromUtf8("\xE2\x86\x93"),
					   QStringLiteral("Move filter down"));
	moveFilterDownButton->setEnabled(false);
	connect(moveFilterDownButton, &QPushButton::clicked, this,
		[this]() { MoveSelectedFilter(false); });
	tbLayout->addWidget(moveFilterDownButton);

	tbLayout->addStretch();

	filtersPanel = new QWidget(this);
	auto *panelLayout = new QVBoxLayout(filtersPanel);
	panelLayout->setContentsMargins(0, 0, 0, 0);
	panelLayout->setSpacing(0);
	panelLayout->addWidget(filtersScroll, 1);
	panelLayout->addWidget(toolbar);
	filtersPanel->setMinimumHeight(100);

	addWidget(filtersPanel);
}

void SourceDock::EnableFilters()
{
	filtersEnabled_ = true;
	if (filtersPanel) {
		filtersPanel->setVisible(true);
		return;
	}
	if (!source)
		return;

	CreateFiltersWidget();

	signal_handler_t *sh = obs_source_get_signal_handler(source);
	filterAddSig.Connect(sh, "filter_add", OnFilterListChanged, this);
	filterRemoveSig.Connect(sh, "filter_remove", OnFilterListChanged,
				this);
	reorderFiltersSig.Connect(sh, "reorder_filters", OnFilterListChanged,
				  this);

	RebuildFilterSections();
}

void SourceDock::DisableFilters()
{
	filtersEnabled_ = false;
	if (!filtersPanel)
		return;
	filtersPanel->setVisible(false);
}

bool SourceDock::FiltersEnabled()
{
	return filtersEnabled_;
}

/* -------------------------------------------------------- */
/* Transform editor                                          */
/* -------------------------------------------------------- */

void SourceDock::EnableTransform()
{
	transformEnabled_ = true;
	if (transformWidget_) {
		transformWidget_->setVisible(true);
		return;
	}
	if (!source)
		return;

	transformWidget_ = new QWidget(this);
	auto *layout = new QVBoxLayout(transformWidget_);
	layout->setContentsMargins(8, 8, 8, 8);
	layout->setSpacing(8);

	/* ---- Toolbar ---- */
	auto *toolbar = new QWidget();
	auto *tb = new QGridLayout(toolbar);
	tb->setContentsMargins(0, 0, 0, 0);
	tb->setSpacing(2);

	auto makeTBtn = [](const QString &text) {
		auto *btn = new QPushButton(text);
		btn->setFlat(true);
		btn->setStyleSheet(
			"QPushButton { padding: 5px; font-size: 11px; }"
			"QPushButton:hover { background-color: #444;"
			"  border-radius: 3px; }");
		return btn;
	};

	int tr = 0;
	{
		auto *b = makeTBtn(QStringLiteral("Edit"));
		b->setToolTip(QStringLiteral("Edit Transform"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (xformItem_)
				obs_frontend_open_sceneitem_edit_transform(
					xformItem_);
		});
		tb->addWidget(b, tr, 0);
	}
	{
		auto *b = makeTBtn(QStringLiteral("Copy"));
		b->setToolTip(QStringLiteral("Copy Transform"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			obs_sceneitem_get_info2(xformItem_,
						&copiedXformInfo);
			obs_sceneitem_get_crop(xformItem_,
					      &copiedCropInfo);
			hasCopiedXform = true;
		});
		tb->addWidget(b, tr, 1);
	}
	{
		auto *b = makeTBtn(QStringLiteral("Paste"));
		b->setToolTip(QStringLiteral("Paste Transform"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_ || !hasCopiedXform)
				return;
			obs_sceneitem_defer_update_begin(xformItem_);
			obs_sceneitem_set_info2(xformItem_,
					       &copiedXformInfo);
			obs_sceneitem_set_crop(xformItem_,
					      &copiedCropInfo);
			obs_sceneitem_defer_update_end(xformItem_);
		});
		tb->addWidget(b, tr, 2);
	}
	{
		auto *b = makeTBtn(QStringLiteral("Reset"));
		b->setToolTip(QStringLiteral("Reset Transform"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			obs_transform_info info = {};
			info.pos.x = 0.0f;
			info.pos.y = 0.0f;
			vec2_set(&info.scale, 1.0f, 1.0f);
			info.rot = 0.0f;
			info.alignment =
				OBS_ALIGN_TOP | OBS_ALIGN_LEFT;
			info.bounds_type = OBS_BOUNDS_NONE;
			obs_sceneitem_crop crop = {};

			obs_sceneitem_defer_update_begin(xformItem_);
			obs_sceneitem_set_info2(xformItem_, &info);
			obs_sceneitem_set_crop(xformItem_, &crop);
			obs_sceneitem_defer_update_end(xformItem_);
		});
		tb->addWidget(b, tr, 3);
	}

	tr = 1;
	{
		auto *b = makeTBtn(QString::fromUtf8("↻ 90\xC2\xB0"));
		b->setToolTip(QStringLiteral("Rotate 90\xC2\xB0 CW"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			vec3 tl = XformGetTL(xformItem_);
			float rot = obs_sceneitem_get_rot(xformItem_) +
				    90.0f;
			if (rot >= 360.0f)
				rot -= 360.0f;
			obs_sceneitem_set_rot(xformItem_, rot);
			obs_sceneitem_force_update_transform(
				xformItem_);
			XformSetTL(xformItem_, tl);
		});
		tb->addWidget(b, tr, 0);
	}
	{
		auto *b = makeTBtn(QString::fromUtf8("↺ 90\xC2\xB0"));
		b->setToolTip(QStringLiteral("Rotate 90\xC2\xB0 CCW"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			vec3 tl = XformGetTL(xformItem_);
			float rot = obs_sceneitem_get_rot(xformItem_) -
				    90.0f;
			if (rot <= -360.0f)
				rot += 360.0f;
			obs_sceneitem_set_rot(xformItem_, rot);
			obs_sceneitem_force_update_transform(
				xformItem_);
			XformSetTL(xformItem_, tl);
		});
		tb->addWidget(b, tr, 1);
	}
	{
		auto *b = makeTBtn(QString::fromUtf8("180\xC2\xB0"));
		b->setToolTip(QString::fromUtf8("Rotate 180\xC2\xB0"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			vec3 tl = XformGetTL(xformItem_);
			float rot = obs_sceneitem_get_rot(xformItem_) +
				    180.0f;
			if (rot >= 360.0f)
				rot -= 360.0f;
			else if (rot <= -360.0f)
				rot += 360.0f;
			obs_sceneitem_set_rot(xformItem_, rot);
			obs_sceneitem_force_update_transform(
				xformItem_);
			XformSetTL(xformItem_, tl);
		});
		tb->addWidget(b, tr, 2);
	}
	{
		auto *b = makeTBtn(QStringLiteral("FlipH"));
		b->setToolTip(QStringLiteral("Flip Horizontal"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			vec3 tl = XformGetTL(xformItem_);
			vec2 scale;
			obs_sceneitem_get_scale(xformItem_, &scale);
			vec2 mul;
			vec2_set(&mul, -1.0f, 1.0f);
			vec2_mul(&scale, &scale, &mul);
			obs_sceneitem_set_scale(xformItem_, &scale);
			obs_sceneitem_force_update_transform(
				xformItem_);
			XformSetTL(xformItem_, tl);
		});
		tb->addWidget(b, tr, 3);
	}
	{
		auto *b = makeTBtn(QStringLiteral("FlipV"));
		b->setToolTip(QStringLiteral("Flip Vertical"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			vec3 tl = XformGetTL(xformItem_);
			vec2 scale;
			obs_sceneitem_get_scale(xformItem_, &scale);
			vec2 mul;
			vec2_set(&mul, 1.0f, -1.0f);
			vec2_mul(&scale, &scale, &mul);
			obs_sceneitem_set_scale(xformItem_, &scale);
			obs_sceneitem_force_update_transform(
				xformItem_);
			XformSetTL(xformItem_, tl);
		});
		tb->addWidget(b, tr, 4);
	}

	tr = 2;
	{
		auto *b = makeTBtn(QStringLiteral("Fit"));
		b->setToolTip(QStringLiteral("Fit to Screen"));
		QObject::connect(b, &QPushButton::clicked, this, [this]() {
			if (!xformItem_)
				return;
			obs_video_info ovi;
			obs_get_video_info(&ovi);
			obs_transform_info info;
			vec2_set(&info.pos, 0.0f, 0.0f);
			vec2_set(&info.scale, 1.0f, 1.0f);
			info.alignment =
				OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
			info.rot = 0.0f;
			vec2_set(&info.bounds,
				 float(ovi.base_width),
				 float(ovi.base_height));
			info.bounds_type = OBS_BOUNDS_SCALE_INNER;
			info.bounds_alignment = OBS_ALIGN_CENTER;
			info.crop_to_bounds =
				obs_sceneitem_get_bounds_crop(
					xformItem_);
			obs_sceneitem_defer_update_begin(xformItem_);
			obs_sceneitem_set_info2(xformItem_, &info);
			obs_sceneitem_defer_update_end(xformItem_);
		});
		tb->addWidget(b, tr, 0);
	}
	{
		auto *b = makeTBtn(QStringLiteral("Stretch"));
		b->setToolTip(QStringLiteral("Stretch to Screen"));
		QObject::connect(b, &QPushButton::clicked, this,
				[this]() {
					if (!xformItem_)
						return;
					obs_video_info ovi;
					obs_get_video_info(&ovi);
					obs_transform_info info;
					vec2_set(&info.pos, 0.0f,
						 0.0f);
					vec2_set(&info.scale, 1.0f,
						 1.0f);
					info.alignment = OBS_ALIGN_LEFT |
							 OBS_ALIGN_TOP;
					info.rot = 0.0f;
					vec2_set(&info.bounds,
						 float(ovi.base_width),
						 float(ovi
							       .base_height));
					info.bounds_type =
						OBS_BOUNDS_STRETCH;
					info.bounds_alignment =
						OBS_ALIGN_CENTER;
					info.crop_to_bounds =
						obs_sceneitem_get_bounds_crop(
							xformItem_);
					obs_sceneitem_defer_update_begin(
						xformItem_);
					obs_sceneitem_set_info2(
						xformItem_, &info);
					obs_sceneitem_defer_update_end(
						xformItem_);
				});
		tb->addWidget(b, tr, 1);
	}
	{
		auto *b = makeTBtn(QStringLiteral("Center"));
		b->setToolTip(QStringLiteral("Center to Screen"));
		QObject::connect(b, &QPushButton::clicked, this,
				[this]() {
					if (!xformItem_)
						return;
					obs_video_info ovi;
					obs_get_video_info(&ovi);
					vec3 tl, br;
					XformGetBox(xformItem_, tl,
						    br);
					float cx = (br.x + tl.x) /
						   2.0f;
					float cy = (br.y + tl.y) /
						   2.0f;
					float scx =
						float(ovi.base_width) /
						2.0f;
					float scy =
						float(ovi.base_height) /
						2.0f;
					vec3 itemTL =
						XformGetTL(xformItem_);
					itemTL.x += scx - cx;
					itemTL.y += scy - cy;
					XformSetTL(xformItem_, itemTL);
				});
		tb->addWidget(b, tr, 2);
	}
	{
		auto *b = makeTBtn(QStringLiteral("CtrV"));
		b->setToolTip(QStringLiteral("Center Vertically"));
		QObject::connect(b, &QPushButton::clicked, this,
				[this]() {
					if (!xformItem_)
						return;
					obs_video_info ovi;
					obs_get_video_info(&ovi);
					vec3 tl, br;
					XformGetBox(xformItem_, tl,
						    br);
					float cy = (br.y + tl.y) /
						   2.0f;
					float scy =
						float(ovi.base_height) /
						2.0f;
					vec3 itemTL =
						XformGetTL(xformItem_);
					itemTL.y += scy - cy;
					XformSetTL(xformItem_, itemTL);
				});
		tb->addWidget(b, tr, 3);
	}
	{
		auto *b = makeTBtn(QStringLiteral("CtrH"));
		b->setToolTip(QStringLiteral("Center Horizontally"));
		QObject::connect(b, &QPushButton::clicked, this,
				[this]() {
					if (!xformItem_)
						return;
					obs_video_info ovi;
					obs_get_video_info(&ovi);
					vec3 tl, br;
					XformGetBox(xformItem_, tl,
						    br);
					float cx = (br.x + tl.x) /
						   2.0f;
					float scx =
						float(ovi.base_width) /
						2.0f;
					vec3 itemTL =
						XformGetTL(xformItem_);
					itemTL.x += scx - cx;
					XformSetTL(xformItem_, itemTL);
				});
		tb->addWidget(b, tr, 4);
	}

	layout->addWidget(toolbar);

	auto subtitle = [](const QString &text) {
		auto *l = new QLabel(text);
		QFont f = l->font();
		f.setBold(true);
		l->setFont(f);
		return l;
	};

	auto tstr = [](const char *key) {
		return QString::fromUtf8(obs_frontend_get_locale_string(key));
	};

	auto makePosSpin = [](double low = -90001.0, double high = 90001.0,
			      double step = 1.0) {
		auto *sb = new QDoubleSpinBox();
		sb->setMinimumWidth(120);
		sb->setMaximumWidth(120);
		sb->setRange(low, high);
		sb->setDecimals(2);
		sb->setSingleStep(step);
		sb->setSuffix(QStringLiteral(" px"));
		return sb;
	};
	auto makeIntSpin = []() {
		auto *sb = new QSpinBox();
		sb->setMinimumWidth(120);
		sb->setMaximumWidth(120);
		sb->setRange(0, 100000);
		sb->setSuffix(QStringLiteral(" px"));
		return sb;
	};

	/* ---- Transform settings ---- */
	auto *xformFrame = new QFrame();
	xformFrame->setFrameShape(QFrame::NoFrame);
	{
		auto *grid = new QGridLayout(xformFrame);
		grid->setContentsMargins(0, 0, 0, 0);
		grid->setHorizontalSpacing(8);
		grid->setVerticalSpacing(2);

		xformPosX_ = makePosSpin();
		xformPosY_ = makePosSpin();
		xformSizeX_ = makePosSpin();
		xformSizeY_ = makePosSpin();

		xformRot_ = new QDoubleSpinBox();
		xformRot_->setMinimumWidth(120);
		xformRot_->setMaximumWidth(120);
		xformRot_->setRange(-360.0, 360.0);
		xformRot_->setDecimals(2);
		xformRot_->setSingleStep(0.1);
		xformRot_->setSuffix(QString::fromUtf8("\xC2\xB0"));

		xformAlign_ = new AlignmentSelector();
		xformAlign_->setAlignment(Qt::AlignTop | Qt::AlignLeft);

		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Position")),
				0, 0, 1, 2);
		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Size")), 0,
				2, 1, 2);
		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Rotation")),
				0, 4);
		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Alignment")),
				0, 5);

		grid->addWidget(new QLabel(QStringLiteral("X")), 1, 0,
				Qt::AlignRight);
		grid->addWidget(xformPosX_, 1, 1);
		grid->addWidget(new QLabel(tstr("Basic.TransformWindow.Width")),
				1, 2, Qt::AlignRight);
		grid->addWidget(xformSizeX_, 1, 3);
		grid->addWidget(xformRot_, 1, 4);
		grid->addWidget(xformAlign_, 1, 5, 2, 1);

		grid->addWidget(new QLabel(QStringLiteral("Y")), 2, 0,
				Qt::AlignRight);
		grid->addWidget(xformPosY_, 2, 1);
		grid->addWidget(new QLabel(tstr("Basic.TransformWindow.Height")),
				2, 2, Qt::AlignRight);
		grid->addWidget(xformSizeY_, 2, 3);

		grid->setColumnStretch(6, 1);
	}
	layout->addWidget(xformFrame);

	/* ---- Bounds settings ---- */
	auto *boundsFrame = new QFrame();
	boundsFrame->setFrameShape(QFrame::NoFrame);
	{
		auto *grid = new QGridLayout(boundsFrame);
		grid->setContentsMargins(0, 0, 0, 0);
		grid->setHorizontalSpacing(8);
		grid->setVerticalSpacing(2);

		xformBoundsType_ = new QComboBox();
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.None"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.Stretch"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.ScaleInner"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.ScaleOuter"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.ScaleToWidth"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.ScaleToHeight"));
		xformBoundsType_->addItem(
			tstr("Basic.TransformWindow.BoundsType.MaxOnly"));

		xformBoundsAlign_ = new AlignmentSelector();
		xformBoundsAlign_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		xformBoundsAlign_->setEnabled(false);

		xformBoundsX_ = makePosSpin(1.0, 90001.0);
		xformBoundsY_ = makePosSpin(1.0, 90001.0);
		xformBoundsX_->setEnabled(false);
		xformBoundsY_->setEnabled(false);

		xformCropToBounds_ = new QCheckBox(
			tstr("Basic.TransformWindow.CropToBounds"));
		xformCropToBounds_->setEnabled(false);

		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Bounds")),
				0, 0, 1, 3);
		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Alignment")),
				0, 3);

		grid->addWidget(xformBoundsType_, 1, 0, 1, 3);
		grid->addWidget(xformBoundsAlign_, 1, 3, 3, 1);

		grid->addWidget(new QLabel(tstr("Basic.TransformWindow.Width")),
				2, 0, Qt::AlignRight);
		grid->addWidget(xformBoundsX_, 2, 1);
		grid->addWidget(xformCropToBounds_, 2, 2);
		grid->addWidget(new QLabel(tstr("Basic.TransformWindow.Height")),
				3, 0, Qt::AlignRight);
		grid->addWidget(xformBoundsY_, 3, 1);

		grid->setColumnStretch(4, 1);
	}
	layout->addWidget(boundsFrame);

	/* ---- Crop settings ---- */
	auto *cropFrame = new QFrame();
	cropFrame->setFrameShape(QFrame::NoFrame);
	{
		auto *grid = new QGridLayout(cropFrame);
		grid->setContentsMargins(0, 0, 0, 0);
		grid->setHorizontalSpacing(8);
		grid->setVerticalSpacing(2);

		xformCropL_ = makeIntSpin();
		xformCropR_ = makeIntSpin();
		xformCropT_ = makeIntSpin();
		xformCropB_ = makeIntSpin();

		grid->addWidget(subtitle(tstr("Basic.TransformWindow.Crop")), 0,
				0, 1, 4);

		grid->addWidget(new QLabel(QStringLiteral("Left")), 1, 0,
				Qt::AlignRight);
		grid->addWidget(xformCropL_, 1, 1);
		grid->addWidget(new QLabel(QStringLiteral("Right")), 1, 2,
				Qt::AlignRight);
		grid->addWidget(xformCropR_, 1, 3);
		grid->addWidget(new QLabel(QStringLiteral("Top")), 2, 0,
				Qt::AlignRight);
		grid->addWidget(xformCropT_, 2, 1);
		grid->addWidget(new QLabel(QStringLiteral("Bottom")), 2, 2,
				Qt::AlignRight);
		grid->addWidget(xformCropB_, 2, 3);

		grid->setColumnStretch(4, 1);
	}
	layout->addWidget(cropFrame);

	layout->addStretch(1);

	addWidget(transformWidget_);

	/* ---- Wire signals ---- */
	for (QDoubleSpinBox *sb : {xformPosX_, xformPosY_, xformSizeX_,
				   xformSizeY_, xformRot_, xformBoundsX_,
				   xformBoundsY_})
		connect(sb,
			QOverload<double>::of(&QDoubleSpinBox::valueChanged),
			this, &SourceDock::ApplyXformFromUI);
	for (QSpinBox *sb : {xformCropL_, xformCropR_, xformCropT_,
			     xformCropB_})
		connect(sb, QOverload<int>::of(&QSpinBox::valueChanged), this,
			&SourceDock::ApplyCropFromUI);
	connect(xformAlign_, &AlignmentSelector::currentIndexChanged, this,
		&SourceDock::XformAlignChanged);
	connect(xformBoundsAlign_, &AlignmentSelector::currentIndexChanged,
		this, &SourceDock::ApplyXformFromUI);
	connect(xformBoundsType_,
		QOverload<int>::of(&QComboBox::currentIndexChanged), this,
		&SourceDock::XformBoundsTypeChanged);
	connect(xformCropToBounds_, &QCheckBox::toggled, this,
		&SourceDock::ApplyXformFromUI);

	xformTimer_ = new QTimer(this);
	xformTimer_->setInterval(300);
	connect(xformTimer_, &QTimer::timeout, this,
		&SourceDock::CheckXformItem);
	xformTimer_->start();
}

void SourceDock::DisableTransform()
{
	transformEnabled_ = false;
	if (xformTimer_) {
		xformTimer_->stop();
	}
	DisconnectXformSignals();
	if (xformItem_) {
		obs_sceneitem_release(xformItem_);
		xformItem_ = nullptr;
	}
	if (!transformWidget_)
		return;
	transformWidget_->setVisible(false);
}

bool SourceDock::TransformEnabled()
{
	return transformEnabled_;
}

obs_sceneitem_t *SourceDock::FindXformItem()
{
	if (!source)
		return nullptr;
	OBSSourceAutoRelease scene_src =
		obs_frontend_get_current_scene();
	if (!scene_src)
		return nullptr;
	obs_scene_t *scene = obs_scene_from_source(scene_src);
	if (!scene)
		return nullptr;
	struct find_by_source {
		obs_source_t *target;
		obs_sceneitem_t *out;
	};
	find_by_source ctx{source, nullptr};
	obs_scene_enum_items(scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto *c = static_cast<find_by_source *>(param);
			if (obs_sceneitem_get_source(item) == c->target) {
				obs_sceneitem_addref(item);
				c->out = item;
				return false;
			}
			return true;
		},
		&ctx);
	return ctx.out;
}

void SourceDock::LoadXformFromItem()
{
	if (!xformItem_)
		return;

	obs_transform_info oti;
	obs_sceneitem_crop crop;
	obs_sceneitem_get_info2(xformItem_, &oti);
	obs_sceneitem_get_crop(xformItem_, &crop);

	obs_source_t *src = obs_sceneitem_get_source(xformItem_);
	uint32_t w = src ? obs_source_get_width(src) : 0;
	uint32_t h = src ? obs_source_get_height(src) : 0;

	xformIgnoreChange_ = true;
	SetXformSignalsBlocked(true);

	xformPosX_->setValue(oti.pos.x);
	xformPosY_->setValue(oti.pos.y);
	xformRot_->setValue(oti.rot);
	xformSizeX_->setValue((double)w * oti.scale.x);
	xformSizeY_->setValue((double)h * oti.scale.y);
	xformAlign_->setCurrentIndex(xformAlignToIndex(oti.alignment));

	bool validSize = (w != 0 && h != 0);
	xformSizeX_->setEnabled(validSize);
	xformSizeY_->setEnabled(validSize);

	xformBoundsType_->setCurrentIndex((int)oti.bounds_type);
	xformBoundsAlign_->setCurrentIndex(
		xformAlignToIndex(oti.bounds_alignment));
	xformBoundsX_->setValue(oti.bounds.x);
	xformBoundsY_->setValue(oti.bounds.y);
	xformCropToBounds_->setChecked(oti.crop_to_bounds);

	xformCropL_->setValue((int)crop.left);
	xformCropR_->setValue((int)crop.right);
	xformCropT_->setValue((int)crop.top);
	xformCropB_->setValue((int)crop.bottom);

	{
		auto type = (obs_bounds_type)oti.bounds_type;
		bool enable = (type != OBS_BOUNDS_NONE);
		xformBoundsAlign_->setEnabled(
			enable && type != OBS_BOUNDS_STRETCH);
		xformBoundsX_->setEnabled(enable);
		xformBoundsY_->setEnabled(enable);
		bool isCover = type == OBS_BOUNDS_SCALE_OUTER ||
			       type == OBS_BOUNDS_SCALE_TO_WIDTH ||
			       type == OBS_BOUNDS_SCALE_TO_HEIGHT;
		xformCropToBounds_->setEnabled(isCover);
	}

	SetXformSignalsBlocked(false);
	xformIgnoreChange_ = false;
}

void SourceDock::ApplyXformFromUI()
{
	if (!xformItem_ || xformIgnoreChange_)
		return;

	obs_source_t *src = obs_sceneitem_get_source(xformItem_);
	uint32_t w = src ? obs_source_get_width(src) : 0;
	uint32_t h = src ? obs_source_get_height(src) : 0;

	obs_transform_info oti;
	obs_sceneitem_get_info2(xformItem_, &oti);

	if (w != 0 && h != 0) {
		oti.scale.x = float(xformSizeX_->value() / (double)w);
		oti.scale.y = float(xformSizeY_->value() / (double)h);
	}
	oti.pos.x = float(xformPosX_->value());
	oti.pos.y = float(xformPosY_->value());
	oti.rot = float(xformRot_->value());
	oti.alignment = xformAlignMap[xformAlign_->currentIndex()];
	oti.bounds_type =
		(obs_bounds_type)xformBoundsType_->currentIndex();
	oti.bounds_alignment =
		xformAlignMap[xformBoundsAlign_->currentIndex()];
	oti.bounds.x = float(xformBoundsX_->value());
	oti.bounds.y = float(xformBoundsY_->value());
	oti.crop_to_bounds = xformCropToBounds_->isChecked();

	obs_sceneitem_set_info2(xformItem_, &oti);
}

void SourceDock::ApplyCropFromUI()
{
	if (!xformItem_ || xformIgnoreChange_)
		return;

	obs_sceneitem_crop crop;
	crop.left = (uint32_t)xformCropL_->value();
	crop.right = (uint32_t)xformCropR_->value();
	crop.top = (uint32_t)xformCropT_->value();
	crop.bottom = (uint32_t)xformCropB_->value();
	obs_sceneitem_set_crop(xformItem_, &crop);
}

void SourceDock::XformBoundsTypeChanged(int index)
{
	if (index < 0)
		return;
	auto type = (obs_bounds_type)index;
	bool enable = (type != OBS_BOUNDS_NONE);
	xformBoundsAlign_->setEnabled(enable &&
				      type != OBS_BOUNDS_STRETCH);
	xformBoundsX_->setEnabled(enable);
	xformBoundsY_->setEnabled(enable);
	bool isCover = type == OBS_BOUNDS_SCALE_OUTER ||
		       type == OBS_BOUNDS_SCALE_TO_WIDTH ||
		       type == OBS_BOUNDS_SCALE_TO_HEIGHT;
	xformCropToBounds_->setEnabled(isCover);
	ApplyXformFromUI();
}

void SourceDock::XformAlignChanged(int index)
{
	if (!xformItem_ || xformIgnoreChange_) {
		ApplyXformFromUI();
		return;
	}

	uint32_t newAlign = xformAlignMap[index];
	{
		vec2 r;
		r.x = 0.5f;
		r.y = 0.5f;
		if (newAlign & OBS_ALIGN_LEFT)
			r.x = 0.0f;
		else if (newAlign & OBS_ALIGN_RIGHT)
			r.x = 1.0f;
		if (newAlign & OBS_ALIGN_TOP)
			r.y = 0.0f;
		else if (newAlign & OBS_ALIGN_BOTTOM)
			r.y = 1.0f;

		obs_transform_info oti;
		obs_sceneitem_crop crop;
		obs_sceneitem_get_info2(xformItem_, &oti);
		obs_sceneitem_get_crop(xformItem_, &crop);

		obs_source_t *src =
			obs_sceneitem_get_source(xformItem_);
		uint32_t srcW = src ? obs_source_get_width(src) : 0;
		uint32_t srcH = src ? obs_source_get_height(src) : 0;

		uint32_t widthForFlip = srcW - crop.left - crop.right;
		uint32_t heightForFlip =
			srcH - crop.top - crop.bottom;
		if (oti.bounds_type != OBS_BOUNDS_NONE) {
			widthForFlip = (uint32_t)oti.bounds.x;
			heightForFlip = (uint32_t)oti.bounds.y;
		}
		{
			vec2 cur;
			cur.x = 0.5f;
			cur.y = 0.5f;
			if (oti.alignment & OBS_ALIGN_LEFT)
				cur.x = 0.0f;
			else if (oti.alignment & OBS_ALIGN_RIGHT)
				cur.x = 1.0f;
			if (oti.alignment & OBS_ALIGN_TOP)
				cur.y = 0.0f;
			else if (oti.alignment & OBS_ALIGN_BOTTOM)
				cur.y = 1.0f;

			float shiftX = (cur.x - r.x) *
				       (float)widthForFlip *
				       oti.scale.x;
			float shiftY = (cur.y - r.y) *
				       (float)heightForFlip *
				       oti.scale.y;

			xformIgnoreChange_ = true;
			xformPosX_->setValue(oti.pos.x - shiftX);
			xformPosY_->setValue(oti.pos.y - shiftY);
			xformIgnoreChange_ = false;
		}
	}
	ApplyXformFromUI();
}

void SourceDock::SetXformSignalsBlocked(bool blocked)
{
	for (QObject *o : std::initializer_list<QObject *>{
		     xformPosX_, xformPosY_, xformSizeX_, xformSizeY_,
		     xformRot_, xformAlign_, xformBoundsType_,
		     xformBoundsAlign_, xformBoundsX_, xformBoundsY_,
		     xformCropToBounds_, xformCropL_, xformCropR_,
		     xformCropT_, xformCropB_})
		o->blockSignals(blocked);
}

void SourceDock::ConnectXformSignals(obs_sceneitem_t *item)
{
	DisconnectXformSignals();
	if (!item)
		return;
	obs_scene_t *scene = obs_sceneitem_get_scene(item);
	if (!scene)
		return;
	obs_source_t *scene_src = obs_scene_get_source(scene);
	if (!scene_src)
		return;
	signal_handler_t *sh =
		obs_source_get_signal_handler(scene_src);
	xformSignal_.Connect(sh, "item_transform",
			     OnXformItemTransform, this);
	xformRemovedSignal_.Connect(sh, "item_remove",
				    OnXformItemRemove, this);
}

void SourceDock::DisconnectXformSignals()
{
	xformSignal_.Disconnect();
	xformRemovedSignal_.Disconnect();
}

void SourceDock::OnXformItemTransform(void *data, calldata_t *params)
{
	auto *self = static_cast<SourceDock *>(data);
	obs_sceneitem_t *item =
		(obs_sceneitem_t *)calldata_ptr(params, "item");
	QMetaObject::invokeMethod(self, [self, item]() {
		if (item == self->xformItem_)
			self->LoadXformFromItem();
	});
}

void SourceDock::OnXformItemRemove(void *data, calldata_t *params)
{
	auto *self = static_cast<SourceDock *>(data);
	obs_sceneitem_t *item =
		(obs_sceneitem_t *)calldata_ptr(params, "item");
	QMetaObject::invokeMethod(self, [self, item]() {
		if (item != self->xformItem_)
			return;
		obs_sceneitem_release(self->xformItem_);
		self->xformItem_ = nullptr;
		self->DisconnectXformSignals();
		self->LoadXformFromItem();
	});
}

void SourceDock::CheckXformItem()
{
	if (!transformEnabled_ || !transformWidget_ ||
	    !transformWidget_->isVisibleTo(this))
		return;

	obs_sceneitem_t *target = FindXformItem();

	if (target == xformItem_) {
		if (target)
			obs_sceneitem_release(target);
		return;
	}

	if (xformItem_) {
		obs_sceneitem_release(xformItem_);
		xformItem_ = nullptr;
	}
	DisconnectXformSignals();

	if (!target)
		return;

	xformItem_ = target;
	ConnectXformSignals(target);
	LoadXformFromItem();
}

void SourceDock::OnFilterListChanged(void *data, calldata_t *)
{
	auto *self = static_cast<SourceDock *>(data);
	QMetaObject::invokeMethod(self, &SourceDock::RebuildFilterSections);
}

void SourceDock::ClearFilterSections()
{
	for (auto &entry : filterEntries) {
		if (entry.section) {
			if (!entry.section->isExpanded())
				collapsedFilters.insert(entry.filter.Get());
			else
				collapsedFilters.erase(entry.filter.Get());
			filtersLayout->removeWidget(entry.section);
			entry.section->deleteLater();
		}
	}
	filterEntries.clear();
}

void SourceDock::RebuildFilterSections()
{
	if (!filtersLayout || !source)
		return;

	ClearFilterSections();

	std::vector<obs_source_t *> filters;
	obs_source_enum_filters(source, source_dock_collect_filter, &filters);

	int insertAt = 0;
	for (obs_source_t *f : filters) {
		FilterEntry entry;
		entry.filter = OBSSource(f);

		OBSDataAutoRelease settings = obs_source_get_settings(f);
		entry.view = new OBSPropertiesView(
			settings.Get(), f,
			(PropertiesReloadCallback)obs_source_properties,
			nullptr,
			(PropertiesVisualUpdateCb)obs_source_update);
		new PropertiesViewAutoHeight(entry.view);

		const char *fname = obs_source_get_name(f);
		entry.section = new FilterCollapsibleSection(
			QString::fromUtf8(fname ? fname : ""), entry.view,
			filtersContainer);
		if (collapsedFilters.count(f))
			entry.section->setExpanded(false);
		if (selectedFilter.Get() == f)
			entry.section->setSelected(true);
		QObject::connect(entry.section->headerButton(),
			&QAbstractButton::clicked, this,
			[this, f]() { SelectFilter(f); });

		signal_handler_t *sh = obs_source_get_signal_handler(f);
		OBSPropertiesView *view = entry.view;
		FilterCollapsibleSection *section = entry.section;

		auto *enabledBox = entry.section->enabledCheckBox();
		enabledBox->setChecked(obs_source_enabled(f));
		QObject::connect(enabledBox, &QAbstractButton::clicked,
			[f](bool checked) {
				obs_source_set_enabled(f, checked);
			});

		auto *removeBtn = entry.section->removeButton();
		OBSSource parentSrc = source;
		OBSSource filterSrc = OBSSource(f);
		QObject::connect(removeBtn, &QToolButton::clicked,
			[parentSrc, filterSrc]() {
				obs_source_filter_remove(parentSrc.Get(),
							 filterSrc.Get());
			});
		entry.enableSig.Connect(
			sh, "enable",
			[](void *data, calldata_t *params) {
				auto *box = static_cast<VisibilityCheckBox *>(
					data);
				bool enabled =
					calldata_bool(params, "enabled");
				QMetaObject::invokeMethod(box,
					[box, enabled]() {
						QSignalBlocker b(box);
						box->setChecked(enabled);
					});
			},
			enabledBox);

		entry.renameSig.Connect(
			sh, "rename",
			[](void *data, calldata_t *params) {
				auto *s = static_cast<
					FilterCollapsibleSection *>(data);
				const char *newName =
					calldata_string(params, "new_name");
				QString name = QString::fromUtf8(
					newName ? newName : "");
				QMetaObject::invokeMethod(s,
					[s, name]() { s->setTitle(name); });
			},
			section);
		entry.updateSig.Connect(
			sh, "update_properties",
			[](void *data, calldata_t *) {
				auto *v = static_cast<OBSPropertiesView *>(
					data);
				QMetaObject::invokeMethod(v,
					[v]() { v->ReloadProperties(); });
			},
			view);

		filtersLayout->insertWidget(insertAt++, entry.section);
		filterEntries.push_back(std::move(entry));
	}

	bool found = false;
	std::set<obs_source_t *> alive;
	for (auto &e : filterEntries) {
		alive.insert(e.filter.Get());
		if (e.filter.Get() == selectedFilter.Get())
			found = true;
	}
	if (!found)
		selectedFilter = nullptr;
	for (auto it = collapsedFilters.begin(); it != collapsedFilters.end();) {
		if (!alive.count(*it))
			it = collapsedFilters.erase(it);
		else
			++it;
	}
	UpdateFilterToolbar();
}

void SourceDock::SelectFilter(obs_source_t *filter)
{
	selectedFilter = OBSSource(filter);
	for (auto &e : filterEntries) {
		if (e.section)
			e.section->setSelected(e.filter.Get() == filter);
	}
	UpdateFilterToolbar();
}

void SourceDock::UpdateFilterToolbar()
{
	if (!moveFilterUpButton || !moveFilterDownButton ||
	    !removeFilterButton)
		return;
	int idx = -1;
	for (size_t i = 0; i < filterEntries.size(); ++i) {
		if (filterEntries[i].filter.Get() == selectedFilter.Get()) {
			idx = (int)i;
			break;
		}
	}
	removeFilterButton->setEnabled(idx >= 0);
	moveFilterUpButton->setEnabled(idx > 0);
	moveFilterDownButton->setEnabled(
		idx >= 0 && idx < (int)filterEntries.size() - 1);
}

void SourceDock::MoveSelectedFilter(bool up)
{
	if (!source || !selectedFilter)
		return;
	obs_source_filter_set_order(source, selectedFilter,
		up ? OBS_ORDER_MOVE_UP : OBS_ORDER_MOVE_DOWN);
}

void SourceDock::ShowAddFilterMenu()
{
	if (!source || !addFilterButton)
		return;

	uint32_t sourceFlags = obs_source_get_output_flags(source);
	bool audio = (sourceFlags & OBS_SOURCE_AUDIO) != 0;
	bool audioOnly = (sourceFlags & OBS_SOURCE_VIDEO) == 0;
	bool asyncSource = (sourceFlags & OBS_SOURCE_ASYNC) != 0;

	auto isCompatible = [&](uint32_t filterFlags, bool async) {
		bool filterVideo = (filterFlags & OBS_SOURCE_VIDEO) != 0;
		bool filterAsync = (filterFlags & OBS_SOURCE_ASYNC) != 0;
		bool filterAudio = (filterFlags & OBS_SOURCE_AUDIO) != 0;
		if (async && ((audioOnly && filterVideo) ||
			      (!audio && !asyncSource) ||
			      (filterAudio && !audio) ||
			      (!asyncSource && !filterAudio)))
			return false;
		return (async && (filterAudio || filterAsync)) ||
		       (!async && !filterAudio && !filterAsync);
	};

	struct TypeEntry {
		QString id;
		QString name;
		bool operator<(const TypeEntry &o) const { return name < o.name; }
	};
	std::vector<TypeEntry> types;
	const char *type_str;
	size_t idx = 0;
	while (obs_enum_filter_types(idx++, &type_str)) {
		uint32_t caps = obs_get_source_output_flags(type_str);
		if (caps & (OBS_SOURCE_DEPRECATED | OBS_SOURCE_CAP_DISABLED |
			    OBS_SOURCE_CAP_OBSOLETE))
			continue;
		if (!isCompatible(caps, true) && !isCompatible(caps, false))
			continue;
		const char *display = obs_source_get_display_name(type_str);
		types.push_back({QString::fromUtf8(type_str),
				 QString::fromUtf8(display ? display
							  : type_str)});
	}
	std::sort(types.begin(), types.end());

	QMenu menu(this);
	if (types.empty()) {
		QAction *empty = menu.addAction(
			QStringLiteral("No compatible filters"));
		empty->setEnabled(false);
	} else {
		OBSSource parentSrc = source;
		for (const TypeEntry &t : types) {
			QAction *act = menu.addAction(t.name);
			QString typeId = t.id;
			QString displayName = t.name;
			QObject::connect(act, &QAction::triggered,
				[parentSrc, typeId, displayName]() {
					QByteArray idUtf8 = typeId.toUtf8();
					QByteArray baseUtf8 =
						displayName.toUtf8();
					QString unique = displayName;
					int n = 2;
					OBSSourceAutoRelease existing;
					while ((existing =
							obs_source_get_filter_by_name(
								parentSrc.Get(),
								unique.toUtf8()
									.constData()))) {
						unique = QString("%1 %2")
								 .arg(displayName)
								 .arg(n++);
					}
					OBSSourceAutoRelease filter =
						obs_source_create(
							idUtf8.constData(),
							unique.toUtf8()
								.constData(),
							nullptr, nullptr);
					if (filter)
						obs_source_filter_add(
							parentSrc.Get(),
							filter);
				});
		}
	}
	QPoint pos = addFilterButton->mapToGlobal(
		QPoint(0, -menu.sizeHint().height()));
	menu.exec(pos);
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

	int propertiesViewIndex = -1;
	if (propertiesView) {
		propertiesViewIndex = indexOf(propertiesView);
		delete propertiesView;
		propertiesView = nullptr;
	}

	if (filtersScroll) {
		filterAddSig.Disconnect();
		filterRemoveSig.Disconnect();
		reorderFiltersSig.Disconnect();
		ClearFilterSections();
	}

	source = source_;

	if (xformItem_) {
		obs_sceneitem_release(xformItem_);
		xformItem_ = nullptr;
	}
	DisconnectXformSignals();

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

	if (propertiesEnabled_) {
		OBSDataAutoRelease settings = obs_source_get_settings(source);
		propertiesView = new OBSPropertiesView(
			settings.Get(), source.Get(),
			(PropertiesReloadCallback)obs_source_properties, nullptr,
			(PropertiesVisualUpdateCb)obs_source_update);
		propertiesView->setMinimumHeight(100);
		if (propertiesViewIndex >= 0)
			insertWidget(propertiesViewIndex, propertiesView);
		else
			addWidget(propertiesView);
	}

	if (filtersEnabled_) {
		CreateFiltersWidget();
		signal_handler_t *sh = obs_source_get_signal_handler(source);
		filterAddSig.Connect(sh, "filter_add", OnFilterListChanged, this);
		filterRemoveSig.Connect(sh, "filter_remove", OnFilterListChanged, this);
		reorderFiltersSig.Connect(sh, "reorder_filters", OnFilterListChanged, this);
		RebuildFilterSections();
	}

	if (transformEnabled_) {
		if (!transformWidget_)
			EnableTransform();
		else
			CheckXformItem();
	}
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
