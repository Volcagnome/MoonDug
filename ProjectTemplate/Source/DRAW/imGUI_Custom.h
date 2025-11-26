#pragma once
#include "../../entt-3.13.1/single_include/entt/entt.hpp"

void RenderScore(entt::registry& registry);
void RenderPlayerLives(entt::registry& registry);
void RenderLoseScreen(entt::registry& registry);
void RenderPauseScreen(entt::registry& registry);
void RenderWinScreen(entt::registry& registry);
void RenderHighScores(entt::registry& registry);
void RenderTitleMenu(entt::registry& registry, entt::entity& vulkanRenderer);