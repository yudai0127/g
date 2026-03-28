#include "CameraController.h"
#include "Camera.h"
#include "Input/InputManager.h"
#include "Stage/StageManager.h"
#include "Easing/easing.h"
#include <cmath>

using namespace DirectX;

CameraController* CameraController::s_instance = nullptr;

// ====================== 内部ユーティリティ ======================
namespace
{
    inline XMVECTOR normalizeXZ(XMVECTOR v)
    {
        v = XMVectorSet(XMVectorGetX(v), 0.0f, XMVectorGetZ(v), 0.0f);
        XMVECTOR len = XMVector3Length(v);
        XMVECTOR nz = XMVectorEqual(len, XMVectorZero());
        v = XMVectorMultiply(v, XMVectorReciprocal(len));
        return XMVectorSelect(v, XMVectorSet(1, 0, 0, 0), nz);
    }

    bool resolveCameraCollision(
        const DirectX::XMFLOAT3& target,
        const DirectX::XMFLOAT3& prevPos,
        DirectX::XMFLOAT3& camPos,
        float sphereRadius,
        int maxIters = 3,
        float margin = 0.05f)
    {
        bool adjusted = false;

        for (int iter = 0; iter < maxIters; ++iter)
        {
            HitResult hit{};
            if (StageManager::instance()->raycast(target, camPos, hit))
            {
                XMVECTOR N = XMVectorZero();
                bool useNormal = false;
                {
                    XMVECTOR nLoad = XMLoadFloat3(&hit.normal);
                    XMVECTOR nLen = XMVector3Length(nLoad);
                    float nlen;
                    XMStoreFloat(&nlen, nLen);
                    if (nlen > 1e-4f)
                    {
                        N = XMVector3Normalize(nLoad);
                        useNormal = true;
                    }
                }

                if (!useNormal)
                {
                    XMVECTOR dir = XMVectorSubtract(XMLoadFloat3(&camPos), XMLoadFloat3(&target));
                    XMVECTOR dirLen = XMVector3Length(dir);
                    float d;
                    XMStoreFloat(&d, dirLen);
                    if (d > 1e-5f) dir = XMVectorScale(dir, 1.0f / d);
                    else dir = XMVectorSet(0, 1, 0, 0);
                    N = dir;
                }

                XMVECTOR H = XMLoadFloat3(&hit.position);
                XMVECTOR push = XMVectorMultiplyAdd(
                    XMVectorReplicate(sphereRadius + margin),
                    N,
                    H);
                XMStoreFloat3(&camPos, push);
                adjusted = true;
                continue;
            }

            {
                HitResult pathHit{};
                if (StageManager::instance()->raycast(prevPos, camPos, pathHit))
                {
                    XMVECTOR nLoad = XMLoadFloat3(&pathHit.normal);
                    XMVECTOR N = XMVector3Normalize(nLoad);
                    XMVECTOR H = XMLoadFloat3(&pathHit.position);
                    XMVECTOR push = XMVectorMultiplyAdd(
                        XMVectorReplicate(sphereRadius + margin),
                        N,
                        H);
                    XMStoreFloat3(&camPos, push);
                    adjusted = true;
                    continue;
                }
            }

            break;
        }

        return adjusted;
    }

    inline XMFLOAT3 LerpFloat3(const XMFLOAT3& a, const XMFLOAT3& b, float t)
    {
        return XMFLOAT3(
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t);
    }

    inline float clampf(float v, float lo, float hi)
    {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    }

    inline XMVECTOR SlerpDirection(XMVECTOR v0, XMVECTOR v1, float t)
    {
        XMVECTOR len0v = XMVector3Length(v0);
        XMVECTOR len1v = XMVector3Length(v1);
        float len0 = XMVectorGetX(len0v);
        float len1 = XMVectorGetX(len1v);

        XMVECTOR v0n = (len0 > 1e-6f) ? XMVector3Normalize(v0) : XMVectorZero();
        XMVECTOR v1n = (len1 > 1e-6f) ? XMVector3Normalize(v1) : XMVectorZero();

        if (XMVector3Equal(v0n, XMVectorZero()) || XMVector3Equal(v1n, XMVectorZero()))
        {
            XMVECTOR lerp = XMVectorLerp(v0n, v1n, t);
            return XMVector3Normalize(lerp);
        }

        float cosTheta = XMVectorGetX(XMVector3Dot(v0n, v1n));
        cosTheta = clampf(cosTheta, -1.0f, 1.0f);

        if (cosTheta > 0.9995f)
        {
            XMVECTOR lerp = XMVectorLerp(v0n, v1n, t);
            return XMVector3Normalize(lerp);
        }
        if (cosTheta < -0.9995f)
        {
            XMVECTOR ort = XMVector3Cross(XMVectorSet(1, 0, 0, 0), v0n);
            if (XMVectorGetX(XMVector3Length(ort)) < 1e-3f)
                ort = XMVector3Cross(XMVectorSet(0, 1, 0, 0), v0n);
            ort = XMVector3Normalize(ort);
            XMVECTOR lerp = XMVectorLerp(v0n, ort, t);
            return XMVector3Normalize(lerp);
        }

        float theta = acosf(cosTheta);
        float sinTheta = sinf(theta);
        float a = sinf((1.0f - t) * theta) / sinTheta;
        float b = sinf(t * theta) / sinTheta;
        XMVECTOR res = XMVectorAdd(XMVectorScale(v0n, a), XMVectorScale(v1n, b));
        return XMVector3Normalize(res);
    }
}

CameraController::CameraController()
{
    s_instance = this;

    inputEase = getEasingFunction(EaseOutQuad);
    positionEase = getEasingFunction(EaseInOutSine);
    collisionEaseIn = getEasingFunction(EaseOutCubic);
    collisionEaseOut = getEasingFunction(EaseOutSine);
    lockonEase = getEasingFunction(EaseInOutCubic);
    angleEase = getEasingFunction(EaseInOutCubic);
    fatalEase = getEasingFunction(EaseInOutSine);

    if (Camera::instance())
    {
        collisionStartPos = *Camera::instance()->getEye();
        collisionEndPos = collisionStartPos;
        lockonStartEye = collisionStartPos;
        lockonStartFocus = *Camera::instance()->getFocus();
        lockonEndEye = lockonStartEye;
        lockonEndFocus = lockonStartFocus;

        position = collisionStartPos;
        target = lockonStartFocus;

        XMVECTOR e = XMLoadFloat3(&position);
        XMVECTOR f = XMLoadFloat3(&target);
        XMVECTOR dir = XMVectorSubtract(e, f);
        float dist = XMVectorGetX(XMVector3Length(dir));
        if (dist > 1e-4f)
        {
            range = dist;
            dir = XMVectorScale(dir, 1.0f / dist);
            angle.y = atan2f(XMVectorGetX(dir), XMVectorGetZ(dir)) + XM_PI;
            angle.x = asinf(XMVectorGetY(dir));
        }
    }
}

CameraController::~CameraController()
{
    if (s_instance == this) s_instance = nullptr;
}

DirectX::XMFLOAT3 CameraController::computeLockonIdealEye(const XMFLOAT3& start, const XMFLOAT3& tgt) const
{
    XMVECTOR p0 = XMLoadFloat3(&start);
    XMVECTOR p1 = XMLoadFloat3(&tgt);

    const float clamped = range;
    XMVECTOR up = XMVectorSet(0, 1, 0, 0);
    XMVECTOR v = XMVectorSubtract(p1, p0);

    float baseY = followPlayerYDuringLockon ? XMVectorGetY(p0) : XMVectorGetY(p1);
    XMVECTOR basePos = XMVectorSet(XMVectorGetX(p0), baseY, XMVectorGetZ(p0), XMVectorGetW(p0));

    XMVECTOR forwardXZ = normalizeXZ(v);
    XMVECTOR back = XMVectorNegate(forwardXZ);
    XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forwardXZ));

    XMVECTOR base = basePos;
    base = XMVectorMultiplyAdd(XMVectorReplicate(clamped), back, base);
    if (lockonStyle != LockonStyle::Frontal)
        base = XMVectorMultiplyAdd(XMVectorReplicate(sideOffset * sideSign), right, base);

    base = XMVectorMultiplyAdd(XMVectorReplicate(upOffset), up, base);

    XMFLOAT3 idealEye;
    XMStoreFloat3(&idealEye, base);
    return idealEye;
}

void CameraController::setLockonTargets(const XMFLOAT3& start, const XMFLOAT3& tgt, bool recomputeSide)
{
    bool wasFree = (mode == Mode::Free);

    lockStart = start;
    lockTarget = tgt;
    if (recomputeSide)
        sideSign = calcSideSign(start, tgt);

    mode = Mode::Lockon;

    if (wasFree)
    {
        if (Camera::instance())
        {
            lockonStartEye = *Camera::instance()->getEye();
            lockonStartFocus = *Camera::instance()->getFocus();
        }
        lockonEndEye = computeLockonIdealEye(start, tgt);
        lockonEndFocus = tgt;

        lockonEase = getEasingFunction(EaseOutCubic);
        lockonTransitionDuration = 0.2f;

        lockonTransitionTimer = 0.0f;
        lockonTransitionActive = true;
    }
    else
    {
        lockonEndEye = computeLockonIdealEye(start, tgt);
        lockonEndFocus = tgt;
    }
}

void CameraController::updateLockonTargets(const XMFLOAT3& start, const XMFLOAT3& tgt)
{
    lockStart = start;
    lockTarget = tgt;
    lockonEndEye = computeLockonIdealEye(start, tgt);
    lockonEndFocus = tgt;
}

void CameraController::setLockonFixedDistance(bool enable, float distance)
{
    lockonFixedDistance = enable;
    if (distance >= 0.0f)
        lockonDistance = distance;
    else
        lockonDistance = range;
}

void CameraController::startFatalCinematic(const XMFLOAT3& playerPos, const XMFLOAT3& enemyPos, const XMFLOAT3& playerForward)
{
    Camera* cam = Camera::instance();
    if (!cam) return;

    prevEye = *cam->getEye();
    prevFocus = *cam->getFocus();
    prevMode = mode;

    XMVECTOR p = XMLoadFloat3(&playerPos);
    XMVECTOR e = XMLoadFloat3(&enemyPos);

    // 1. プレイヤーから敵への方向ベクトル
    XMVECTOR toEnemy = XMVectorSubtract(e, p);
    float dist = XMVectorGetX(XMVector3Length(toEnemy));
    toEnemy = XMVector3Normalize(toEnemy);

    // 2. プレイヤー前方を基準に「背後から覗き込む」レイアウトを作る
    XMVECTOR up = XMVectorSet(0, 1, 0, 0);
    XMVECTOR fwdPlayer = XMLoadFloat3(&playerForward);
    float fwdLen = XMVectorGetX(XMVector3Length(fwdPlayer));
    if (fwdLen < 1e-4f) fwdPlayer = toEnemy;          // フォールバック
    else fwdPlayer = XMVector3Normalize(fwdPlayer);
    XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, fwdPlayer));

    // 3. 注視点（敵の胸元）
    XMVECTOR focusV = XMVectorAdd(e, XMVectorSet(0, 1.2f, 0, 0));
    XMStoreFloat3(&fatalFocus, focusV);

    // 4. 背後から寄る開始・終了位置
    const float backStart = 4.0f;
    const float backEnd = 4.0f;
    const float sideStart = 0.00f;
    const float sideEnd = 0.0f;
    const float upStart = 2.0f;
    const float upEnd = 2.5f;

    // 開始：プレイヤー背後（前方の逆方向）＋肩越しに少し右へ
    XMVECTOR startEyeV =
        XMVectorAdd(p,
            XMVectorAdd(
                XMVectorScale(fwdPlayer, -backStart),
                XMVectorAdd(XMVectorScale(right, sideStart),
                    XMVectorScale(up, upStart))));

    // 終了：敵方向へ少し前進しつつ背後寄りの位置
    XMVECTOR endEyeV =
        XMVectorAdd(p,
            XMVectorAdd(
                XMVectorScale(fwdPlayer, -backEnd),
                XMVectorAdd(XMVectorScale(right, sideEnd),
                    XMVectorScale(up, upEnd))));
    // 敵方向へほんの少し寄せて被写体を大きく
    endEyeV = XMVectorAdd(endEyeV, XMVectorScale(toEnemy, 0.8f));

    XMStoreFloat3(&fatalStartEye, startEyeV);
    XMStoreFloat3(&fatalEndEye, endEyeV);

    mode = Mode::Fatal;
    fatalDuration = 0.1f;
    fatalEase = getEasingFunction(EaseOutCubic);
    const float startProgress = 0.35f;
    fatalTimer = fatalDuration * startProgress;
    fatalExitActive = false;
}

void CameraController::endFatalCinematic()
{
    if (mode != Mode::Fatal)
        return;

    if (Camera::instance())
    {
        fatalEye = *Camera::instance()->getEye();
        fatalFocus = *Camera::instance()->getFocus();
    }

    fatalExitActive = true;
    fatalExitTimer = 0.0f;
    fatalExitDuration = 0.18f;         
    fatalEase = getEasingFunction(EaseOutCubic);
}

void CameraController::update(float elapsedTime)
{
    const XMFLOAT3 prevCameraPos = position;

    if (mode == Mode::Fatal)
    {
        if (fatalExitActive)
        {
            fatalExitTimer += elapsedTime;
            float t = clampf(fatalExitTimer / fatalExitDuration, 0.0f, 1.0f);
            double e = fatalEase ? fatalEase(t) : t;

            position = LerpFloat3(fatalEye, prevEye, static_cast<float>(e));
            target = LerpFloat3(fatalFocus, prevFocus, static_cast<float>(e));

            Camera::instance()->setLookAt(position, target, XMFLOAT3(0, 1, 0));

            if (t >= 1.0f)
            {
                mode = prevMode;
                activeFocusPoint = target;

                // 角度と距離を復帰させておく（Free軌道を破綻させないため）
                XMVECTOR ePos = XMLoadFloat3(&position);
                XMVECTOR fPos = XMLoadFloat3(&target);
                XMVECTOR dir = XMVectorSubtract(ePos, fPos);
                float dist = XMVectorGetX(XMVector3Length(dir));
                if (dist > 1e-4f)
                {
                    range = dist;
                    dir = XMVectorScale(dir, 1.0f / dist);
                    angle.y = atan2f(XMVectorGetX(dir), XMVectorGetZ(dir)) + XM_PI;
                    angle.x = asinf(XMVectorGetY(dir));
                }
                fatalExitActive = false;
            }
            return;
        }

        fatalTimer += elapsedTime;
        float t = clampf(fatalTimer / fatalDuration, 0.0f, 1.0f);

        // イージングを強めにかける (EaseOut系にすると、後半の動きがゆっくりになり注視しやすい)
        double e = fatalEase ? fatalEase(t) : t;

        // 1. カメラ位置の線形補間
        XMVECTOR currentEye = XMVectorLerp(XMLoadFloat3(&fatalStartEye), XMLoadFloat3(&fatalEndEye), (float)e);
        XMFLOAT3 nextPos;
        XMStoreFloat3(&nextPos, currentEye);

        
        resolveCameraCollision(fatalFocus, prevCameraPos, nextPos, 0.3f);

        // 3. シェイク処理 (ヒットした瞬間を強調)
        if (t > 0.1f && t < 0.3f) {
            float s = sinf(t * 100.0f) * 0.1f;
            nextPos.y += s;
        }

        Camera::instance()->setLookAt(nextPos, fatalFocus, XMFLOAT3(0, 1, 0));
        return;
    }
    

    // ===== Free モード =====
    if (mode == Mode::Free)
    {
        GamePad* gamepad = InputManager::instance()->getGamePad();

        float rawAx = 0.0f, rawAy = 0.0f;
        if (skipInputFrames > 0) {
            --skipInputFrames;
        }
        else if (gamepad) {
            rawAx = gamepad->getAxisRX();
            rawAy = -gamepad->getAxisRY();
        }

        if (fabsf(rawAx - inputTargetX) > 1e-4f) { inputStartX = smoothedAx; inputTargetX = rawAx; inputTimerX = 0.0f; }
        if (fabsf(rawAy - inputTargetY) > 1e-4f) { inputStartY = smoothedAy; inputTargetY = rawAy; inputTimerY = 0.0f; }

        if (inputTimerX < inputRampDuration) {
            inputTimerX += elapsedTime;
            if (inputTimerX > inputRampDuration) inputTimerX = inputRampDuration;
            float t = clampf(inputTimerX / inputRampDuration, 0.0f, 1.0f);
            double e = inputEase ? inputEase(t) : t;
            smoothedAx = inputStartX + (inputTargetX - inputStartX) * static_cast<float>(e);
        }
        else {
            smoothedAx = inputTargetX;
        }

        if (inputTimerY < inputRampDuration) {
            inputTimerY += elapsedTime;
            if (inputTimerY > inputRampDuration) inputTimerY = inputRampDuration;
            float t = clampf(inputTimerY / inputRampDuration, 0.0f, 1.0f);
            double e = inputEase ? inputEase(t) : t;
            smoothedAy = inputStartY + (inputTargetY - inputStartY) * static_cast<float>(e);
        }
        else {
            smoothedAy = inputTargetY;
        }

        if (holdFocusFrames > 0)
        {
            if (fabsf(smoothedAx) > 0.1f || fabsf(smoothedAy) > 0.1f)
            {
                holdFocusFrames = 0;
            }
            else
            {
                --holdFocusFrames;
                Camera::instance()->setLookAt(position, freezeFocus, XMFLOAT3(0, 1, 0));
                return;
            }
        }

        float rotSpeed = rollSpeed * elapsedTime;

        if (angleTransitionActive)
        {
            angleTransitionTimer += elapsedTime;
            float t = clampf(angleTransitionTimer / angleTransitionDuration, 0.0f, 1.0f);
            double e = angleEase ? angleEase(t) : t;
            angle.x = angleStart.x + (angleTarget.x - angleStart.x) * static_cast<float>(e);
            angle.y = angleStart.y + (angleTarget.y - angleStart.y) * static_cast<float>(e);
            if (t >= 1.0f) angleTransitionActive = false;
        }
        else
        {
            angle.x += smoothedAy * rotSpeed;
            angle.y += smoothedAx * rotSpeed;
        }

        angle.x = clampf(angle.x, minAngleX, maxAngleX);
        if (angle.y < -XM_PI) angle.y += XM_2PI;
        if (angle.y > XM_PI)  angle.y -= XM_2PI;

        const float CenterHeight = 1.2f;
        XMVECTOR pivotVec = XMVectorAdd(XMLoadFloat3(&target), XMVectorSet(0, CenterHeight, 0, 0));

        XMMATRIX R = XMMatrixRotationRollPitchYaw(angle.x, angle.y, 0);
        XMVECTOR forward = R.r[2];
        XMVECTOR idealEyeVec = XMVectorSubtract(pivotVec, XMVectorScale(forward, range));

        XMFLOAT3 idealEye;
        XMStoreFloat3(&idealEye, idealEyeVec);
        XMFLOAT3 currentPivot;
        XMStoreFloat3(&currentPivot, pivotVec);

        XMFLOAT3 corrected = idealEye;
        resolveCameraCollision(currentPivot, prevCameraPos, corrected, 0.5f, 3, 0.05f);

        float t = clampf(elapsedTime / positionBlendDuration, 0.0f, 1.0f);
        double e = positionEase ? positionEase(t) : t;
        float lerpFactor = static_cast<float>(e);

        position.x += (corrected.x - position.x) * lerpFactor;
        position.y += (corrected.y - position.y) * lerpFactor;
        position.z += (corrected.z - position.z) * lerpFactor;

        activeFocusPoint.x += (currentPivot.x - activeFocusPoint.x) * lerpFactor;
        activeFocusPoint.y += (currentPivot.y - activeFocusPoint.y) * lerpFactor;
        activeFocusPoint.z += (currentPivot.z - activeFocusPoint.z) * lerpFactor;

        Camera::instance()->setLookAt(position, activeFocusPoint, XMFLOAT3(0, 1, 0));
        return;
    }

    // ===== Lockon モード =====
    XMVECTOR p0 = XMLoadFloat3(&lockStart);
    XMVECTOR p1 = XMLoadFloat3(&lockTarget);

    XMStoreFloat3(&newTarget, p1);

    const float baseY = followPlayerYDuringLockon ? XMVectorGetY(p0) : XMVectorGetY(p1);
    XMVECTOR basePos = XMVectorSet(XMVectorGetX(p0), baseY, XMVectorGetZ(p0), XMVectorGetW(p0));

    XMVECTOR v = XMVectorSubtract(p1, basePos);
    XMVECTOR forwardXZ = normalizeXZ(v);
    XMVECTOR back = XMVectorNegate(forwardXZ);

    float clamped = range;
    XMVECTOR up = XMVectorSet(0, 1, 0, 0);
    XMVECTOR right = XMVector3Normalize(XMVector3Cross(up, forwardXZ));

    XMVECTOR base = basePos;
    base = XMVectorMultiplyAdd(XMVectorReplicate(clamped), back, base);
    if (lockonStyle != LockonStyle::Frontal)
        base = XMVectorMultiplyAdd(XMVectorReplicate(sideOffset * sideSign), right, base);
    base = XMVectorMultiplyAdd(XMVectorReplicate(upOffset), up, base);

    XMFLOAT3 idealEye;
    XMStoreFloat3(&idealEye, base);

    XMFLOAT3 corrected = idealEye;
    bool collided = resolveCameraCollision(newTarget, prevCameraPos, corrected, 0.5f, 3, 0.05f);

    if (lockonTransitionActive)
    {
        lockonTransitionTimer += elapsedTime;
        float t = clampf(lockonTransitionTimer / lockonTransitionDuration, 0.0f, 1.0f);
        double e = lockonEase ? lockonEase(t) : t;

        lockonEndEye = corrected;
        lockonEndFocus = newTarget;

        XMVECTOR sEye = XMLoadFloat3(&lockonStartEye);
        XMVECTOR sFocus = XMLoadFloat3(&lockonStartFocus);
        XMVECTOR eEye = XMLoadFloat3(&lockonEndEye);
        XMVECTOR eFocus = XMLoadFloat3(&lockonEndFocus);

        XMVECTOR blendedEyeVec = XMVectorLerp(sEye, eEye, static_cast<float>(e));

        XMVECTOR startDir = XMVectorSubtract(sFocus, sEye);
        XMVECTOR endDir = XMVectorSubtract(eFocus, eEye);
        XMVECTOR slerpDir = SlerpDirection(startDir, endDir, static_cast<float>(e));

        float startLen = XMVectorGetX(XMVector3Length(startDir));
        float endLen = XMVectorGetX(XMVector3Length(endDir));
        float blendedLen = startLen + (endLen - startLen) * static_cast<float>(e);

        XMVECTOR blendedFocusVec = XMVectorAdd(blendedEyeVec, XMVectorScale(slerpDir, blendedLen));

        XMStoreFloat3(&position, blendedEyeVec);
        XMStoreFloat3(&target, blendedFocusVec);

        if (t >= 1.0f)
            lockonTransitionActive = false;
    }
    else
    {
        if (collided)
        {
            if (collisionPhase != CollisionPhase::ZoomIn)
            {
                collisionPhase = CollisionPhase::ZoomIn;
                collisionTimer = 0.0f;
                collisionStartPos = position;
                collisionEndPos = corrected;
            }
            else
            {
                collisionEndPos = corrected;
            }
        }
        else
        {
            if (collisionPhase == CollisionPhase::ZoomIn)
            {
                collisionPhase = CollisionPhase::ZoomOut;
                collisionTimer = 0.0f;
                collisionStartPos = position;
                collisionEndPos = idealEye;
            }
            else if (collisionPhase == CollisionPhase::ZoomOut)
            {
                collisionEndPos = idealEye;
            }
        }

        if (collisionPhase == CollisionPhase::ZoomIn || collisionPhase == CollisionPhase::ZoomOut)
        {
            float dur = (collisionPhase == CollisionPhase::ZoomIn) ? collisionDurationIn : collisionDurationOut;
            collisionTimer += elapsedTime;
            float t = clampf(collisionTimer / dur, 0.0f, 1.0f);
            double e = (collisionPhase == CollisionPhase::ZoomIn ? (collisionEaseIn ? collisionEaseIn(t) : t)
                : (collisionEaseOut ? collisionEaseOut(t) : t));
            position = LerpFloat3(collisionStartPos, collisionEndPos, static_cast<float>(e));
            if (t >= 1.0f) collisionPhase = CollisionPhase::None;
        }
        else
        {
            float t = clampf(elapsedTime / positionBlendDuration, 0.0f, 1.0f);
            double e = positionEase ? positionEase(t) : t;
            position.x += (corrected.x - position.x) * static_cast<float>(e);
            position.y += (corrected.y - position.y) * static_cast<float>(e);
            position.z += (corrected.z - position.z) * static_cast<float>(e);
        }

        {
            float t = clampf(elapsedTime / positionBlendDuration, 0.0f, 1.0f);
            double e = positionEase ? positionEase(t) : t;
            target.x += (newTarget.x - target.x) * static_cast<float>(e);
            target.y += (newTarget.y - target.y) * static_cast<float>(e);
            target.z += (newTarget.z - target.z) * static_cast<float>(e);
        }
    }

    Camera::instance()->setLookAt(position, target, XMFLOAT3(0, 1, 0));
}

float CameraController::calcSideSign(const DirectX::XMFLOAT3& p1, const DirectX::XMFLOAT3& p2) const
{
    DirectX::XMFLOAT2 v{ position.x - target.x, position.z - target.z };
    float vl = sqrtf(v.x * v.x + v.y * v.y);
    if (vl > 1e-5f) { v.x /= vl; v.y /= vl; }

    DirectX::XMFLOAT2 n{ p1.x - p2.x, p1.z - p2.z };
    float nl = sqrtf(n.x * n.x + n.y * n.y);
    if (nl > 1e-5f) { n.x /= nl; n.y /= nl; }

    return ((v.x * n.y) - (v.y * n.x) < 0.0f) ? +1.0f : -1.0f;
}

void CameraController::releaseLockon()
{
    Camera* cam = Camera::instance();
    if (cam)
    {
        XMVECTOR camPos = XMLoadFloat3(cam->getEye());
        XMVECTOR currentFocus = XMLoadFloat3(cam->getFocus());

        XMVECTOR newOrbitCenter = XMLoadFloat3(&this->target);
        newOrbitCenter = XMVectorAdd(newOrbitCenter, XMVectorSet(0, upOffset, 0, 0));

        XMVECTOR dirToOrbit = XMVectorSubtract(newOrbitCenter, camPos);
        XMVECTOR lenVec = XMVector3Length(dirToOrbit);
        float lenf = 0.0f;
        XMStoreFloat(&lenf, lenVec);

        if (lenf > 1e-6f)
        {
            dirToOrbit = XMVectorScale(dirToOrbit, 1.0f / lenf);

            float newY = atan2f(XMVectorGetX(dirToOrbit), XMVectorGetZ(dirToOrbit));
            float xzLen = sqrtf(XMVectorGetX(dirToOrbit) * XMVectorGetX(dirToOrbit) + XMVectorGetZ(dirToOrbit) * XMVectorGetZ(dirToOrbit));
            float newX = atan2f(-XMVectorGetY(dirToOrbit), xzLen);

            angle.x = newX;
            angle.y = newY;
        }

        float newRange = 0.0f;
        XMStoreFloat(&newRange, XMVector3Length(XMVectorSubtract(camPos, newOrbitCenter)));
        range = newRange;

        XMStoreFloat3(&position, camPos);

        skipInputFrames = 1;

        XMStoreFloat3(&freezeFocus, currentFocus);
        XMStoreFloat3(&activeFocusPoint, currentFocus);
        focusTransitionAlpha = 0.0f;
    }

    mode = Mode::Free;
    lockonTransitionActive = false;
}