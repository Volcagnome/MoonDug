#pragma once
enum class GameState 
{
    TITLE,
    PLAYING,
    PAUSED,
    GAMEOVER
};

class GameStates
{
public:
    static GameState currentState;
};