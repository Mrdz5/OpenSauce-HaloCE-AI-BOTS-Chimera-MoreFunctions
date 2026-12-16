echo *.bak* >> .gitignore
del /s /q release_bots\*.bak*
git config user.name "Mrdz5"
git config user.email "crmartinez197070@gmail.com"
git reset
git add .
git commit -m "Release v2.0: Bots SP/MP, Ventana F10, Extractor BSP Python, Fase 2A Scenery/FiringPositions y Fase 2B CheApe"
git branch -M main
git remote add origin https://github.com
git push -u origin main
