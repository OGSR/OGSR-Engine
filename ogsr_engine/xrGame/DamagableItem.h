#pragma once

class CDamagableItem
{
protected:
    u16 m_levels_num;
    float m_max_health;
    u16 m_level_applied;

public:
    CDamagableItem();
    virtual ~CDamagableItem() = default;
    virtual void Init(float max_health, u16 level_num);
    void HitEffect();
    void RestoreEffect();
    float DamageLevelToHealth(u16 dl);

    virtual float Health() = 0;

protected:
    u16 DamageLevel();
    virtual void ApplyDamage(u16 level);
};

class CDamagableHealthItem : public CDamagableItem
{
    typedef CDamagableItem inherited;
    float m_health{};

public:
    virtual void Init(float max_health, u16 level_num);
    void Hit(float P);
    void SetHealth(float health) { m_health = health; }
    virtual float Health() { return m_health; }
};
