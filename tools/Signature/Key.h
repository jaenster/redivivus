#pragma once










struct Key
{
    struct Num
    {
        unsigned       m_size;
        unsigned char* m_data;
    };

    Num m_modulus;
    Num m_privExponent;
    Num m_pubExponent;

    Key();
    Key(unsigned modulusSize, const unsigned char* modulus,
        unsigned privExponentSize, const unsigned char* privExponent,
        unsigned pubExponentSize, const unsigned char* pubExponent);
    ~Key();

    bool Load(const char* filename);
    bool Save(const char* filename);
    bool SavePublic(const char* filename);
    void Dump();
};
