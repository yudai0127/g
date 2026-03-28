#include "StageManager.h"

void StageManager::update(float elapsedTime)
{
    for (Stage* stage : stages)
    {
        stage->update(elapsedTime);
    }

}

void StageManager::render(ID3D11DeviceContext* dc)
{
    for (Stage* stage : stages)
    {
        stage->render(dc);
    }
}

void StageManager::renderShadow(ID3D11DeviceContext* dc)
{
	for (Stage* stage : stages)
	{
		stage->renderShadow(dc);
	}
}



void StageManager::clear()
{
    for (Stage* stage : stages)
    {
        delete stage;
    }
    stages.clear();
}



//　レイキャスト
bool StageManager::raycast(const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& end, HitResult& hit)
{
	bool result = false;

	//　1回目の判定は距離最大にしておく必要がある
	HitResult oldHit = {};
	oldHit.distance = FLT_MAX;

	//　全てのステージとレイキャスト
	for (Stage* stage : stages)
	{
		if (stage->raycast(start, end, hit))
		{
			result = true;
			//　当たっていたら、今回のステージの方が近いかどうかチェック
			if (oldHit.distance > hit.distance)
			{
				//　今回の方が近かったら hit 情報を上書きし result にtrue
				oldHit = hit;
			}
		}
	}
	hit = oldHit;

	return result;
}

