#include "SceneManager.h"

void SceneManager::update(float elapsedTime)
{
    // 「次のシーン」が設定されているか？
    if (nextScene != nullptr)
    {
        // 「現在のシーン」を破棄
        clear();

        // 「次のシーン」を「現在のシーン」として設定
        currentScene = nextScene;

        // 「次のシーン」を nullptr を代入
        nextScene = nullptr;

        // シーンを初期化
        if (currentScene->isReady()==false)
        {
            currentScene->initialize();
        }
    }
    if (currentScene != nullptr)
    {
        currentScene->update(elapsedTime);
    }
}

void SceneManager::render()
{
    if (currentScene != nullptr)
    {
        currentScene->render();
    }
}

void SceneManager::clear()
{
    if (currentScene != nullptr)
    {
        currentScene->finalize();
        delete currentScene;
        currentScene = nullptr;
    }
}

void SceneManager::changeScene(Scene* scene)
{
    // 次のシーンとして設定
    nextScene = scene;
}
