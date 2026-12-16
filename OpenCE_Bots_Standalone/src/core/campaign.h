#pragma once

void CampaignInit();
void CampaignShutdown();
void CampaignSetCount(int count);
int  CampaignGetCount();
void CampaignTick();
bool CampaignIsActive();
