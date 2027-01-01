#pragma once
//Constant values
#define DELUSIVE_PIXEL_SCALE 64.0f
//Gameplay and animation advance in fixed ticks, independent of the display refresh rate
#define DELUSIVE_TICKS_PER_SECOND 60
#define DELUSIVE_TICK_SECONDS (1.0f / DELUSIVE_TICKS_PER_SECOND)
//UI is laid out on this screen size and scaled to fit the real one
#define UI_REFERENCE_WIDTH 1920.0f
#define UI_REFERENCE_HEIGHT 1080.0f

//Default asset path stuff
#define DEFAULT_VERT "../assets/shaders/vertex.glsl"
#define DEFAULT_FRAG "../assets/shaders/fragment.glsl"
#define DEFAULT_TEXT_VERT "../assets/shaders/text.vert"
#define DEFAULT_TEXT_FRAG "../assets/shaders/text.frag"
#define DEFAULT_UI_VERT "../assets/shaders/ui.vert"
#define DEFAULT_UI_FRAG "../assets/shaders/ui.frag"
#define DEFAULT_FONT "../assets/fonts/pixel_arial_11/PIXEARG_.TTF"
#define DEFAULT_COLL_VERT "../assets/shaders/collider_vert.glsl"
#define DEFAULT_COLL_FRAG "../assets/shaders/collider_frag.glsl"

#define DEFAULT_SPRITE "../assets/sprites/star.jpg"
#define TALISMAN_STRING "../assets/sprites/HPSystem/string.png"
#define DEFAULT_TALISMAN "../assets/sprites/HPSystem/BasicTalisman.png"

#define SCENE_PATH "../assets/scenes/"
#define SCENE_EXT ".scene"
#define AGENT_PATH "../assets/agents/"
#define AGENT_EXT ".agent"
#define ANIM_PATH "../assets/animations/"
#define ANIM_EXT ".anim"
#define ATTACK_PATH "../assets/attacks/"
#define ATTACK_EXT ".attacks"
#define CANVAS_PATH "../assets/canvases/"
#define CANVAS_EXT ".canvas"

#define AGENTS_FOLDER "../assets/agents/"
#define SCENES_FOLDER "../assets/scenes/"
#define ANIMS_FOLDER "../assets/animations/"
#define SPRITE_FOLDER "../assets/sprites/"
#define FONT_FOLDER "../assets/fonts/"
#define SOUND_FOLDER "../assets/sounds/"

//Source folders the editor writes new enemy scripts into
#define ENEMY_SCRIPT_HEADER_FOLDER "../DelusiveScripts/include/Scripts/EnemyLogic/"
#define ENEMY_SCRIPT_SOURCE_FOLDER "../DelusiveScripts/src/Scripts/EnemyLogic/"
