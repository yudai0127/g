#pragma once
#include <DirectXMath.h>
#include "Easing/easing.h"

class CameraController
{
public:
    CameraController();
    ~CameraController();

    static CameraController* instance() { return s_instance; }

    // フレーム更新
    void update(float elapsedTime);

    // 自由カメラ用ターゲット設定
    void setTarget(const DirectX::XMFLOAT3& target) { this->target = target; mode = Mode::Free; }

    // ロックオン開始/更新
    void setLockonTargets(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& target, bool recomputeSide = true);
    void updateLockonTargets(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& target);
    void toggleLockonSide() { sideSign *= -1.0f; }

    enum class LockonStyle { Shoulder, Frontal };
    void setLockonStyle(LockonStyle s) { lockonStyle = s; }

    void setLockonFixedDistance(bool enable, float distance = -1.0f);
    void setFreeUsesLockonLayout(bool enable) { freeUsesLockonLayout = enable; }
    void releaseLockon();

    void setLockonFollowPlayerY(bool enable) { followPlayerYDuringLockon = enable; }

    // ロックオン状態取得
    bool isLockedOn() const { return mode == Mode::Lockon; }

    // 致命演出カメラ
    void startFatalCinematic(const DirectX::XMFLOAT3& playerPos, const DirectX::XMFLOAT3& enemyPos, const DirectX::XMFLOAT3& playerForward);
    void endFatalCinematic();
    bool isFatalActive() const { return mode == Mode::Fatal; }

    // 汎用
    void setRange(float r) { range = r; }

private:
    enum class Mode { Free, Lockon, Fatal };

    // Free モード
    DirectX::XMFLOAT3 target = { 0, 0, 0 };
    DirectX::XMFLOAT3 newPosition = { 0, 0, 0 };
    DirectX::XMFLOAT3 angle = { DirectX::XMConvertToRadians(15), 0, 0 };
    float rollSpeed = DirectX::XMConvertToRadians(120);
    float range = 4.0f;
    float maxAngleX = DirectX::XMConvertToRadians(75);
    float minAngleX = DirectX::XMConvertToRadians(-60);
    DirectX::XMFLOAT3 position = { 0, 0, 0 };
    DirectX::XMFLOAT3 newTarget = { 0, 0, 0 };

    // Lockon モード
    Mode mode = Mode::Free;
    DirectX::XMFLOAT3 lockStart = { 0, 0, 0 };
    DirectX::XMFLOAT3 lockTarget = { 0, 0, 0 };
    float lengthMin = 2.0f;
    float lengthMax = 6.0f;
    float sideSign = 1.0f;
    float sideOffset = 0.0f;
    float upOffset = 1.2f;
    bool  lockonFixedDistance = true;
    float lockonDistance = 4.0f;
    float lockonCollisionRadius = 0.35f;
    float lockonCollisionMargin = 0.05f;
    float lockonTargetCollisionLift = 0.6f;
    bool freeUsesLockonLayout = true;
    LockonStyle lockonStyle = LockonStyle::Frontal;

    // Fatal 演出
    DirectX::XMFLOAT3 fatalEye = { 0, 0, 0 };
    DirectX::XMFLOAT3 fatalFocus = { 0, 0, 0 };
    DirectX::XMFLOAT3 prevEye = { 0, 0, 0 };
    DirectX::XMFLOAT3 prevFocus = { 0, 0, 0 };
    Mode prevMode = Mode::Free;
    bool fatalExitActive = false;
    float fatalExitTimer = 0.0f;
    float fatalExitDuration = 0.25f;
    easingFunction fatalEase = nullptr;

    int skipInputFrames = 0;
    int holdFocusFrames = 0;
    DirectX::XMFLOAT3 freezeFocus = { 0, 0, 0 };
    DirectX::XMFLOAT3 activeFocusPoint = { 0, 0, 0 };
    float focusTransitionAlpha = 1.0f;

    // 入力イージング
    float inputRampDuration = 0.08f;
    float smoothedAx = 0.0f, smoothedAy = 0.0f;
    float inputTimerX = 0.0f, inputTimerY = 0.0f;
    float inputStartX = 0.0f, inputStartY = 0.0f;
    float inputTargetX = 0.0f, inputTargetY = 0.0f;
    easingFunction inputEase = nullptr;

    // 角度補間
    bool angleTransitionActive = false;
    float angleTransitionTimer = 0.0f;
    float angleTransitionDuration = 0.18f;
    DirectX::XMFLOAT3 angleStart;
    DirectX::XMFLOAT3 angleTarget;
    easingFunction angleEase = nullptr;

    // 位置補間
    float positionBlendDuration = 0.05f;
    easingFunction positionEase = nullptr;

    // 衝突補正
    enum class CollisionPhase { None, ZoomIn, ZoomOut };
    CollisionPhase collisionPhase = CollisionPhase::None;
    float collisionTimer = 0.0f;
    float collisionDurationIn = 0.05f;
    float collisionDurationOut = 0.4f;
    DirectX::XMFLOAT3 collisionStartPos;
    DirectX::XMFLOAT3 collisionEndPos;
    bool wasCollidingLastFrame = false;
    easingFunction collisionEaseIn = nullptr;
    easingFunction collisionEaseOut = nullptr;

    // ロックオン遷移
    bool lockonTransitionActive = false;
    float lockonTransitionTimer = 0.0f;
    float lockonTransitionDuration = 0.15f;
    DirectX::XMFLOAT3 lockonStartEye;
    DirectX::XMFLOAT3 lockonStartFocus;
    DirectX::XMFLOAT3 lockonEndEye;
    DirectX::XMFLOAT3 lockonEndFocus;
    easingFunction lockonEase = nullptr;
    bool keepLockonEyeOnEnter = false;

    float calcSideSign(const DirectX::XMFLOAT3& p1, const DirectX::XMFLOAT3& p2) const;
    DirectX::XMFLOAT3 computeLockonIdealEye(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& tgt) const;
    bool followPlayerYDuringLockon = false;

    static CameraController* s_instance;


    float fatalTimer = 0.0f;
    float fatalDuration = 1.0f; // 演出の総時間（アニメーションに合わせる）
    DirectX::XMFLOAT3 fatalStartEye;
    DirectX::XMFLOAT3 fatalEndEye;
    float originalFov = DirectX::XMConvertToRadians(45.0f); // 元の画角を保存


};