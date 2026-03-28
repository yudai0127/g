#include "Effect.h"
#include "EffectManager.h"
#include "Graphics/DeviceManager.h"

Effect::Effect(const char* filename)
{
    //排他処理
    std::lock_guard<std::mutex> lock(DeviceManager::instance()->getMutex());
    

    // ファイル名は UTF-16 しか対応していないので文字コードを変換
    char16_t utf16Filename[256];
    Effekseer::ConvertUtf8ToUtf16(utf16Filename, 256, filename);

    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    // Effekseer のエフェクトを読み込み
    effekseerEffect = Effekseer::Effect::Create(effekseerMgr, (EFK_CHAR*)utf16Filename);
}

Effekseer::Handle Effect::play(const DirectX::XMFLOAT3* position, float scale)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    // 再生と位置設定
    Effekseer::Handle handle = effekseerMgr->Play(effekseerEffect, position->x, position->y, position->z);

    // 拡大率の変更
    effekseerMgr->SetScale(handle, scale, scale, scale);

    return handle;
}


void Effect::stop(Effekseer::Handle handle)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    effekseerMgr->StopEffect(handle);
}

bool Effect::isPlaying(Effekseer::Handle handle)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();
    return effekseerMgr->Exists(handle);
}

void Effect::setPosition(Effekseer::Handle handle, const DirectX::XMFLOAT3* position)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    effekseerMgr->SetLocation(handle, position->x, position->y, position->z);
}

void Effect::setScale(Effekseer::Handle handle, const DirectX::XMFLOAT3* scale)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    effekseerMgr->SetScale(handle, scale->x, scale->y, scale->z);
}

void Effect::setMatrix(Effekseer::Handle handle, const DirectX::XMFLOAT4X4* matrix)
{
    Effekseer::ManagerRef effekseerMgr = EffectManager::instance()->getEffekseerMgr();

    Effekseer::Matrix43 m{};
    // 3x3 回転・スケール
    m.Value[0][0] = matrix->_11; m.Value[0][1] = matrix->_12; m.Value[0][2] = matrix->_13;
    m.Value[1][0] = matrix->_21; m.Value[1][1] = matrix->_22; m.Value[1][2] = matrix->_23;
    m.Value[2][0] = matrix->_31; m.Value[2][1] = matrix->_32; m.Value[2][2] = matrix->_33;
    // 平行移動（4 行目）
    m.Value[3][0] = matrix->_41; m.Value[3][1] = matrix->_42; m.Value[3][2] = matrix->_43;

    effekseerMgr->SetMatrix(handle, m);
}