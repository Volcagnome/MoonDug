#pragma once
enum class GameState 
{
    TITLE,
    PLAYING,
    PAUSED,
    GAMEOVER,
    HIGHSCORES
};

class GameStates
{
public:
    static GameState currentState;
};